# Vela 模式匹配（当前实现）

本文记录 `match` 已经实现的模式语义，以及刻意的边界。它取代旧文档
“match 只绑定单层名字、不支持嵌套模式”的说明。

## 1. 语法

```vela
match e {
    A | B(x) | C(y, z) if cond {
        ...
    }
    Wrap(Small(n)) {
        ...
    }
    _ {
        ...
    }
    else {
        ...
    }
}
```

- 一个 arm = 模式 [`if` guard] `{` 块 `}`；`match` 仍是语句，不是表达式。
- 模式种类：
  - `_`：通配，匹配任何值，不绑定。
  - `else`：与 `_` 等价，但保留为“最后一个 arm”的逃生写法；`else` 后面
    再有 arm 仍是错误（`an else arm must be the last arm of a match`）。
  - variant 模式：`V` 或 `V(p1, ..., pn)`；按位置递归匹配 payload，字段数
    必须等于 variant 的字段数，类型必须匹配；每个子模式自身可以是任意模式
    （`_`、绑定、另一个 variant 模式）。
  - 名字模式（绑定）：payload 位置下一个裸名字，若它不是该位置期望 enum
    的 variant，就是绑定；它匹配一切，把值按值复制进 arm 的局部变量。
  - or 模式：arm 顶层的 `p1 | p2 | ...`；所有 alternative 必须绑定完全
    相同的名字集合（且类型一致），每个名字在单个模式内只能出现一次。
- guard：`pat if expr { ... }`；`expr` 必须是 bool。guard 在绑定已经写入
  之后求值，可以看到该 arm 的绑定；guard 为假时继续尝试后面的 arm。

## 2. 绑定与求值

- 绑定是 arm 块的局部变量（resolver 分配普通 frame slot；与其他局部变量
  一样遵守作用域与遮蔽规则）。
- 绑定得到的是 payload 的**值拷贝**（与赋值/声明的值语义一致）；guard 与
  body 看到的绑定在解释器和 LLVM 后端行为相同。
- or 模式的所有 alternative 共享同一条绑定的槽位；实际匹配的 alternative
  负责写它。
- subject 只求值一次；guard 失败不改变 subject，也不消耗它的值。

## 3. 穷尽性与可达性

checker 对每个 `match` 做模式矩阵检查（覆盖只统计无 guard 的 arm）：

- 覆盖：按 subject enum 的每个 variant 拆分，递归检查 payload 元组；`_` 或
  绑定整行覆盖，其余列只能由构造模式拆分；全部变体被覆盖即穷尽。payload
  是 enum 时递归使用同一规则，所以 `Wrap(Small(n))` + `Wrap(Zero)` 覆盖
  `Wrap`，而只写 `Wrap(Small(n))` 不是穷尽。
- guard 不参与覆盖：`Red if c` 不能使 `Red` 被覆盖。因此非穷尽 match 是
  类型错误；函数是否“所有路径都 return”的检查同样把有 guard 的 arm 排除
  在覆盖之外。
- 可达性：按 arm 顺序，把此前无 guard arm 的 alternative 当作矩阵；当前 arm
  至少一个 alternative 若还能匹配一个未覆盖的值则可达，否则报
  `this match arm is unreachable: ...`。同名 variant 只有当更早的 arm 已经
  完全覆盖该 variant（含嵌套 payload）时才算重复。例如
  `Wrap(Small(n))`、`Wrap(Zero)` 之后的 `Wrap(_)` 不可达；`Wrap(Small(n))`
  与 `Wrap(Zero)` 本身都可达。
- 限制（实现边界，不是语义承诺）：矩阵列数上限 32、行数上限 128。超出的
  极端模式会被保守地判为不可证穷尽（报非穷尽错误）；or 模式中单个
  alternative 的冗余（一个 arm 整体仍可达，但其中一个 alternative 已被覆盖）
  不单独报告。

## 4. 名字解析

- 顶层 pattern 名字必须是 variant（可由 checker 报
  `belongs to enum ...` 之类的错误：subject 与模式的 enum 必须一致）。
- payload 位置的名字是类型导向的：名字是期望 enum 的 variant 时是 variant
  模式；否则是绑定。这使 `Wrap(Zero)` 与 `Wrap(inner)` 同时成立。
- enum 成员名在模块内仍必须唯一：`Color.Red` 这种按类型的同名消歧未实现；
  `alias.Variant`（模块别名限定）在嵌套模式里也可用。模块加载器会把文件内
  的 variant 重写为模块限定名，并同步重写所有 kind-49 模式节点。

## 5. LLVM 布局与解释器

- LLVM 后端中一个 enum 值的 payload 是若干 i64 cell；一个 payload 本身是
  enum 时，它的值在该位置占 `1 + 其最宽 payload` 个 cell（内层 tag 在前）。
  该布局由 `ll_payload_cells` / `ll_enum_cells` 递归计数；构造、赋值、
  按值复制、嵌套模式绑定都使用它。
- 值类型不能含自身：resolver 除原有的直接自载荷拒绝外，还拒绝经过其他
  enum/struct 的环（如 `A -> B -> A` 或 `A -> S -> A`），因为按值布局必然
  无限；解释器的一 cell 一字段布局虽能表示，但语言规则以后端无关的理由
  拒绝它。
- 解释器用递归的 `pat_test` / `pat_bind`（先测试、后绑定）实现同一规则；
  LLVM 用 continuation-passing 的 `ll_pat_test` 发射分支。
- enum 声明的值拷贝（`mut b: E = a`）在解释器也复制块而不是共享引用，与
  LLVM 的值语义一致。

## 6. 尚未支持

- struct payload 的结构模式（`Outer(Point(x, y))`）：struct payload 只能
  整体绑定或 `_`；
- 字面量模式（int/str/bool 常量）；
- payload 里嵌套的 or 模式（`Wrap(Small(n) | Zero)`）：`|` 目前只允许在 arm
  顶层；
- 按 enum 类型消歧同名的 variant（`Color.Red`）；
- match 作为表达式（当前仍是语句）。
