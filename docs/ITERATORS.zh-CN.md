# Vela 迭代器协议与 `for x in expr`

本文描述这次落地的迭代器/生成器切片：一个由结构体方法组成的**迭代器协议**，
以及由它驱动的 Python 风格 `for x in expr`。同一套规则在解释器与 LLVM 后端
（以及 checker 的类型判断）里由同一组查询函数给出，见
`compiler/pkgs/core/src/type_info.vel` 的 `iter_*`。

> **状态说明（main `6590f11`，2026-12-30）**：本文是迭代器协议落地时的切片记录；
> 协议、`for x in expr` 语义、路径 `compiler/pkgs/core/src/type_info.vel` 与
> `library/std/src/iter/mod.vel` 仍对应当前树。当前编译器已是 9 包、40 个库模块
> 的 workspace（570/0、1,010 captures、fixpoint 54,736,467、1,281 tracked files；
> 历史：`c79dbc7` 时为 546/0、974 captures、54,242,435、1,232 tracked），
> 泛型/约束（函数/struct + trait）与所有权/安全引用第一、第二切片已落地（`c79dbc7`/
> `de21926`：含返回引用+单输入生命周期省略、重借用、复合赋值、引用调方法；仍缺
> NLL/显式生命周期等，不可宣称比 Rust 安全）；但 `std.iter`
> 的适配器仍都是具体类型（`TakeSpan`/`EnumerateSpan` 等），本文 §7 的
> “没有泛型/trait”应读作“当时没有；现在有泛型，但通用 `map/filter/zip` 适配器
> 仍未实现”。§1–§8 的历史切片结论与已知缺口保留，未把未完成项写成完成。

## 1. 之前是什么样

- `for` 只接受 `range(...)`：`for i in range(0, n, step)` 是唯一形式，节点里直接
  存三个整数界；数组与字符串只能用下标循环。
- 没有用户自定义的可迭代类型，也没有 `next()`/`done` 这种类型化的“下一个值/
  结束值”。

## 2. 协议

### 2.1 步进值（`Step`）

`next()` 的返回类型必须是一个 **enum**，且恰好有两个变体：

- 一个**无 payload** 的变体表示“结束”；
- 一个**恰好带一个 payload 字段**的变体表示“下一个值”，其字段类型就是元素类型 `T`。

协议按**形状**识别，不按变体名：`SpanDone`/`SpanValue(v)`、`Done`/`Value(v)` 都
可以。因为要求一个文件内变体名唯一，按形状识别让同一个模块里可以放多个迭代器
（`std.iter` 就是这么做的）。变体的运行时 tag 是变体记录下标 + 1，与 `match`
读取的 tag 是同一个数。

### 2.2 迭代器（iterator）

一个 **struct**，带方法：

```vela
def next(mut self: T) -> Step
```

`mut self` 让 `next` 推进迭代器自身的状态；也允许 `self`（无状态迭代器）。
迭代器状态就是普通字段：整数、`str`、其它 struct，都按 Vela 的值语义复制。

### 2.3 可迭代值（iterable）

`for x in expr` 接受四类 `expr`：

| `expr` 的静态类型 | 元素类型 `T` | 说明 |
|---|---|---|
| `Array[T, N]` | `T` | 按下标顺序；元素复制进循环变量；`str` 元素是 `str`，struct/enum 元素保持其类型 |
| `str` | `str` | 每次产出一个**单字节字符**，与 `s[i]` 相同（当前 `str` 仍是字节串） |
| 迭代器 struct | value 变体的 payload 类型 | 先把值复制进循环自己的槽位，再反复 `next()` |
| 带 `iter(self) -> I` 的 struct | `I` 的元素类型 | 每次进入循环调用一次 `iter()`，得到新的迭代器 `I`，然后按上一行驱动 |

`iter()` 的返回值必须是上面意义的迭代器；`next` 方法按名字在 struct 的方法表里
查找（`iter` 同理）。

## 3. `for x in expr` 的语义

1. `expr` **只求值一次**（数组、字符串、`iter()` 的结果都是如此）。
2. 取到迭代器：
   - 数组/`str`：编译器用下标循环直接实现（与手写 `for i in range(len)` 等价，
     但没有 `len` 上限，`str` 的每次产出是一次单字节切片）；
   - 迭代器 struct：**复制**该值到循环自己的槽位（Vela 的 struct 是值语义）；
     因此 `for x in it` 不会消耗循环外的 `it`，也允许 `it` 不是 `mut` 绑定——
     这一点与“`it.next()` 要求 `mut` 接收者”一致；
   - 带 `iter()` 的 struct：调用一次 `iter()`，迭代它返回的新迭代器。
3. 每次迭代调用 `next()`：
   - 得到“结束”变体 → 循环结束；
   - 得到“值”变体 → 把那个 payload 字段**复制**进循环变量 `x`（`x` 是循环块里的
     新局部变量，可以遮蔽外层同名绑定，循环结束后不可见），然后执行循环体。
4. `break` 跳出循环，`continue` 进入下一次 `next()`，`return` 从函数返回。
5. 迭代器自身也遵守值语义：修改循环变量不会回写数组或迭代器；数组元素在循环体内
   被修改时，后续迭代读到的是最新值（数组是引用语义的容器）。

## 4. 生成器 / 惰性

没有引入 `yield` 关键字或协程状态机。一个**惰性生成器就是一个实现了协议的
struct**：每次 `next()` 计算并返回一个值，状态只存在它自己的字段里。例如标准库
`std.iter.fib(n)` 只保存三个整数，逐个产出前 `n` 个 Fibonacci 数；
`std.iter.span(0, 1000000000, 1)` 不分配任何表。

这也是 C#/Rust 的 `Iterator` 风格与 Python `yield` 的差别：调用方写 `next()`，
没有编译器的状态机改写。`for x in expr` 不需要知道迭代器是“生成器”还是普通
struct。

## 5. 标准库 `std.iter`

`library/std/src/iter/mod.vel` 完全用协议写成的用户类型（编译器对它们没有任何
特判）：

| API | 类型 | 产出 | 说明 |
|---|---|---|---|
| `span(start, stop, step)` | `Span` | `int` | 与 `range(...)` 相同的半开区间和方向；`step == 0` 时 `panic` |
| `chars(s)` | `Chars` | `str` | 逐字节字符（与 `for c in s` 相同） |
| `take_span(s, n)` | `TakeSpan` | `int` | 适配器：包装一个 `Span`，最多产出 `n` 个值 |
| `enumerate_span(s)` | `EnumerateSpan` | `Pair` | 适配器：产出 `Pair(index, value)`（struct payload） |
| `fib(n)` | `Fib` | `int` | 惰性生成前 `n` 个 Fibonacci 数 |
| `Pair.iter()` | `PairIter` | `int` | `Pair` 是**可迭代值**而不是迭代器：`iter()` 每次返回新的 `PairIter` |

```vela
import std.iter as iter

def main() -> None {
    mut total: int = 0
    for i in iter.span(0, 10, 2) {
        total += i
    }
    print(total)                      # 20
    for p in iter.enumerate_span(iter.span(10, 13, 1)) {
        print(p.index, p.value)
    }
}
```

## 6. 检查与诊断

- resolver 在 `for x in expr` 处根据迭代器协议算出循环变量类型（元素 packed
  kind 与 shape row 写进节点表），因此循环变量在循环体里是**带类型的**
  （`x.field`、传参、算术都按 `T` 检查）。
- 不可迭代的值（`int`、普通 struct 等）被拒绝：
  `this value is not iterable: ...`，位置在 `for` 行。
- `next` 的返回类型不是合法 `Step`（不是 enum、变体数不是 2、没有无 payload
  变体或没有单 payload 变体）同样在 resolver 处拒绝。
- `for` 循环变量与块内其它声明一样受“同一作用域不可重名、跨块可遮蔽”的规则
  约束；`break`/`continue` 只能在循环内（沿用现有规则）。
- 共享的查询在 `compiler/pkgs/core/src/type_info.vel`：`iter_next_of`、`iter_iter_of`、
  `iter_sid_of`、`iter_step_row`、`iter_done_tag`、`iter_value_tag`、
  `iter_step_value_packed`、`iter_step_ok`、`iter_elem_packed`。resolver、
  checker（scope 类型）、解释器与 LLVM 后端共用它们，避免四个阶段各有各的
  “迭代器”定义。

## 7. 已知缺口（这次没有做）

- **`yield` / 推导式 / `with`**：没有做。没有 `yield` 协程状态机；没有
  `[x for x in ...]` 推导式；没有上下文管理器语法糖。它们都是这个协议之上的
  后续切片，不是靠特判能正确补齐的。
- **泛型适配器**：切片落地时没有泛型/trait，所以 `std.iter` 的适配器
  （`TakeSpan`、`EnumerateSpan`）是具体类型。当前编译器已有泛型函数/struct +
  trait 约束与闭包，但 `std.iter` 仍用这些具体适配器，真正通用的 `map/filter/
  zip` 仍未实现，留给对应切片。
- **enum 作为 payload**：LLVM 后端现有布局只允许标量/`str`/struct 作为 enum
  payload（嵌套 enum 在 `ll_payload_cells` 被拒绝）；因此 `Step` 的 value 变体
  不能携带 enum。解释器同样按该限制的语义走（不额外支持）。
- **迭代器值的复制**：`for x in it` 复制迭代器，所以它不推进外部的 `it`。要
  逐个手动推进，直接 `it.next()`；要可重复迭代，用带 `iter()` 的类型（如
  `Pair`）。
- **数组迭代仅限局部数组绑定**（LLVM 后端与下标访问的限制相同）：`for x in f()`
  其中 `f()` 返回数组，在解释器可运行，但 LLVM 后端会明确拒绝。
- **`str` 仍是字节串**：`for c in s` 与 `s[i]` 一样按字节产出；Unicode 码点迭代
  属于 `str` 重新设计（见 REDESIGN.md），这次没有改变 `str` 的语义。
- **修改嵌套字段上的 `mut self` 方法**（已由 ownership 切片修复）：合并 main
  `84e0e00` 之前，解释器里 `o.inner.bump()` 不会推进字段；`team/ownership` 的
  `place_cell` 修复后解释器与 LLVM 一致（`forin_iterator.vel` 在合并后的树上
  两条路径都通过）。`std.iter` 的适配器仍用“局部副本 + 写回”，在修复前后都给出
  相同结果（见 `TakeSpan.next` 注释）。

## 8. 测试

- `tests/cases/core/forin_array.vel`：数组迭代（int/str/struct 数组、参数数组、
  嵌套循环、遮蔽、`break`/`continue`）。
- `tests/cases/core/forin_str.vel`：字符串迭代（字符、拼接、`break`/`continue`、
  空串、参数）。
- `tests/cases/core/forin_iterator.vel`：用户 struct 迭代器（int/str/float/struct
  payload、`iter()` 返回新迭代器、手动 `next()`、值语义、嵌套、提前 `return`）。
- `tests/cases/core/forin_interleaved.vel`：两个同时存活的迭代器互不共享状态
  （不是单个固定槽）、惰性源只在 `next` 被调用时前进、嵌套独立迭代器、循环副本
  语义。
- `tests/cases/core/forin_stdlib_iter.vel`：`std.iter` 的所有类型与适配器。
- `tests/cases/core/forin_not_iterable.vel`、`forin_bad_step.vel`、
  `forin_missing_next.vel`：拒绝用例。
- 每个 `run` 用例都在解释器与 LLVM 两条路径上执行并逐字节比对 golden；
  `tests/golden/digests.txt` 的 lex/parse 锁随编译器源码更新重录。
