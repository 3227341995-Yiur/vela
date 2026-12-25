# 内置 Option[T] / Result[T, E] 与 `?`（当前实现切片）

本文记录这一批落地的类型系统语义。它是对
[TYPE_SYSTEM_AUDIT.zh-CN.md](TYPE_SYSTEM_AUDIT.zh-CN.md) 第 2 节
“泛型与约束 / Result、空值与错误传播”的一个垂直切片；**用户自定义泛型
仍不存在**，这里实现的是两个内置预置泛型枚举、它们的构造与模式、以及
`?` 早返回传播。

## 1. 类型

- `Option[T]` / `Result[T, E]` 可以出现在任何类型注解的位置（函数参数与
  返回、`struct` 字段、`enum` payload、局部绑定、数组元素类型）。
- 它们是**具体实例化**的枚举：`Option[int]`、`Result[int, str]` 各是一个
  普通枚举，注册在枚举/变体/结构布局表里（`Option.Some` 等的 payload
  类型由实例化决定）。解析阶段按类型拼写物化一次
  （`Option<int>`、`Result<int, str>`，嵌套时先内后外），随后 checker、
  解释器、LLVM 后端都按普通枚举处理，没有按类型擦除的机器整数。
- 类型参数参与类型相等：`Option[int]` 与 `Option[str]` 是两个不同的
  枚举，`match` 与赋值不会混淆。payload 的类型由实例化决定并在构造/模式
  绑定时检查。
- `Option` / `Result` 两个字是保留的预置类型名：不能再声明同名
  `struct`、`enum`、`def`、局部或参数。类型实参数量在解析时固定
  （1 个 / 2 个）。
- 空值：语言没有 null；`None` 仍是 unit 类型/字面量，与 `Option.None`
  是两件事（`Option.None` 必须限定）。

## 2. 构造：限定名、需要期望类型

构造器是限定拼写，不占用全局变体名（因此用户枚举仍可用 `Ok`、`Err` 等名字）：

```
Option.Some(value)   Option.None
Result.Ok(value)     Result.Err(error)
```

- 构造器的**实例化由期望类型决定**：声明注解、参数类型、返回类型、
  struct 字段，或外层构造器已解析出的 payload 类型。
  `Result.Ok(x)` 的 `E`、`Option.None` 的 `T` 在表达式自身里看不见，
  所以没有期望类型时被拒绝（例如 `print(Result.Ok(1))`、
  `print(Option.None)`），诊断会说明需要哪种上下文。这是有意不做
  隐式推断；需要时先写 `r: Result[int, str] = ...`。
- 载荷按实例化后的变体字段检查：`Result[int, str]` 的 `Ok` 载荷必须是
  `int`，`Err` 必须是 `str`，`Option[Point]` 的 `Some` 必须是 `Point`。
  整数宽度像绑定规则那样可相遇（如 `i32` 值进 `int` 载荷）；不做其它
  隐式转换。
- 构造器被解析（checker）后，编译器的内部表示就是普通的枚举变体构造：
  解释器和 LLVM 后端没有“Option/Result 特判”。

## 3. 模式与穷尽性

```
match r {
    Result.Ok(v) { use(v) }
    Result.Err(e) { report(e) }
}
```

- 模式同样写限定名：`Option.Some(v)`、`Option.None`、`Result.Ok(v)`、
  `Result.Err(e)`。变体由匹配对象的**具体枚举**决定；因此
  `match maybe_int(3) { ... }` 这样以调用结果为对象也能解析。
  对象类型不可知时（例如未绑定类型的临时值）会给出明确拒绝，提示先把
  对象绑定到有类型的局部。
- `match` 的穷尽性是既有枚举规则：没有 `else` 时必须覆盖该实例化的每个
  变体（`Option` 两个、`Result` 两个）；缺少的变体名字（`Err`/`None` 等）
  会在诊断里逐个点名。`else` 仍是最后兜底，不能重复。
- 模式绑定拿到 payload 的类型（标量、`str`、`struct` 都可用）。

## 4. `expr?`：早返回传播

- 操作数必须是 `Option[T]` 或 `Result[T, E]`（由 checker 的表达式类型确定）。
- 只能出现在返回同类预置枚举的函数里：
  - 操作数是 `Option[T]` 时，所在函数返回 `Option[U]`（`U` 可与 `T` 不同）；
  - 操作数是 `Result[T, E]` 时，所在函数返回 `Result[U, E']`，且
    `E` 与 `E'` 必须是同一 packed 类型（整数宽度按绑定规则可相遇）；
    不支持 `From`/隐式错误转换。
  - 跨族（Option 的 `?` 在 Result 函数里，或反之）以及非预置枚举返回类型
    都会被拒绝。`?` 因此也不能出现在返回 `None` 的 `main` 里。
- 求值语义：
  - 先求值一次操作数；`Ok(v)`/`Some(v)` 时表达式的值就是 `v`；
  - `Err(e)`/`None` 时立即以该失败变体结束**当前函数**：`Result` 把
    原 error payload 复制进返回实例的 `Err` 变体（成功类型 `U` 可以不同），
    `Option` 返回当前函数的 `None`；
  - 失败后同一表达式中其后的操作数、语句和分支都不再求值（测试
    `option_result_question` 用 noicy 调用序列固定了这一点）；没有隐藏的
    unwrap、panic 或丢弃错误。
- `?` 可以出现在声明初始化、赋值、`return` 表达式、调用实参、`if`
  条件、二元/一元表达式内部等任何表达式位置（后置运算符，优先级最高）。
- 限制（当前切片有意拒绝，直至两个执行器都能正确实现）：
  - 函数体含 `defer` 或 `errdefer` 时禁止 `?`：早返回路径还没有运行清理
    链，拒绝比静默跳过清理诚实。
  - 失败路径的清理/早返回由解释器检查 `unwind` 标志与 LLVM 的提前
    `ret` 实现；成功路径在两种执行器里都直接产出 payload。
- 允许的返回转换只有 `Result[T, E]` → 返回 `Result[U, E]`（错误类型相同）
  与 `Option[T]` → 返回 `Option[U]`；实例化的 payload 在构造/模式处已经
  静态确定。

## 5. 实现位置（便于继续扩展）

- 词法/解析：`?` 是新的后置运算符（节点 kind 51；kind 48 已是 lambda）；`Option[T]`、
  `Result[T, E]` 的注解在 `parse_type` 里解析成带实参的临时类型记录；
  `Option.Some` / `Result.Ok` 这类限定构造器与模式被折叠成带点的名字句柄。
- 解析器（resolver）：`prelude_materialize` 在顶层名字注册之后、成员类型
  打包之前，把每个实例化物化为合成枚举（变体名带 `@实例化` 后缀以避免
  全局变体重名）；`walk_arm` 按匹配对象的枚举解析限定模式并把变体号写进
  arm 节点的 `NT_VAL`；`walk_expr` 对 `?` 的操作数继续解析。
- 检查器：`ck_expect` 按期望的预置枚举类型解析构造器并检查载荷
  （`ck_resolve_ctor`），并把 callee 改写成普通 `SYM_VARIANT`；
  `ck_qtry` 检查 `?` 的操作数/返回类型并填写节点表
  （成功变体、失败变体、返回枚举的失败变体、payload packed 类型）；
  `ck_match` 用 arm 的已解析变体号做重复与穷尽性判断。
- 解释器：`?` 求值到失败时用 `set_variant` 在函数返回目标（`vm.rdst`）
  构造返回枚举的失败变体、置 `vm.unwind`；每个求值/调用/语句步骤检查它，
  调用边界清掉它。`match` 读 arm 的 `NT_VAL`。
- LLVM 后端：`ll_try_expr` 比较 tag，失败块经隐藏返回指针写入返回枚举
  （复制 error payload），`br` 到函数出口；成功块用 `ll_enum_take` 取出
  payload。`ll_match` 读 arm 的 `NT_VAL`。
- 运行时无新增 C 符号；两个执行器都不特判 Option/Result。

## 6. 目前仍缺的（不要当成已实现）

- 用户自定义泛型：泛型 `struct`/`enum`/`def`、类型参数推断、约束/trait、
  单态化用户泛型都不存在；这里只有两个内置类型及其实例化。
- `?` 的错误类型转换（`From` 风格）与在带 `defer`/`errdefer` 函数里的
  早返回清理尚未实现（被 checker 明确拒绝）。
- LLVM 后端对“枚举 payload 是枚举”的旧限制仍在
  （`Option[Option[int]]`、`Result[Option[int], str]` 等在该后端会被拒绝），
  payload 为数组同样不支持；解释器可以表示，但切片不承诺这些形状。
- 没有可空类型/null 引用模型（Vela 本来没有 null；`Option` 表达缺失值，
  unit 的 `None` 与 `Option.None` 不混用）。
- `Option`/`Result` 的标准库辅助函数（map/unwrap_or 等）尚未提供；它们应在
  用户泛型/约束落地后作为库级函数写出，而不是加编译器特判。

## 7. 测试

- `tests/cases/core/option_result_basic.vel`（run，解释器与原生双跑）：
  两个类型、标量/`str`/`struct` payload、限定构造、限定模式、`else`、
  以调用结果为 `match` 对象。
- `tests/cases/core/option_result_question.vel`（run，双跑）：`?` 的成功
  值、同类返回转换（`Result[int, str]` → `Result[str, str]`、`Option`）、
  多级 `?`、表达式与 `if` 条件内的 `?`、失败后副作用不再发生的顺序证据。
- 拒绝用例（`tests/golden/<name>.err` 记录精确诊断）：
  `option_result_missing_arm`（穷尽性）、`option_result_payload_type`
  （载荷类型）、`option_result_ctor_family`（构造器族）、
  `option_question_in_result`（跨族 `?`）、`option_none_no_expected`
  （无期望类型）、`result_question_error_type`（错误类型不一致）、
  `result_question_in_none_fn`（非预置返回类型）、
  `result_question_with_defer`（defer 下的 `?`）、
  `result_ctor_no_expected`（无期望类型构造）。
