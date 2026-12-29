# Vela 类型系统与语义审计

本文把当前原型的缺口和下一阶段必须满足的语言规则写清楚。这里列出的
closures、Result/错误传播、模式完备性、所有权/生命周期等**不是已实现特性**，
不能因为某个后端能跑某段程序就当成语言语义完成。generics 在 2026-12 的
第一切片里落地面向函数/结构体与 trait 约束的静态单态化（见
[GENERICS.zh-CN.md](GENERICS.zh-CN.md)）；该节保留原审计目标，并标明仍未
覆盖的部分（泛型 enum、类型实参推断、trait 对象等）。

## 1. 当前表面

- 顶层有函数、struct、enum 与模块可见性；
- 数组长度是类型的一部分（`Array[T, N]`）；整数/浮点宽度是显式类型；
- struct 有字段和方法，enum 有带 payload 的变体；
- match 现在支持嵌套 enum payload 模式、顶层 or 模式、guard 与递归的穷尽/
  可达性检查（见 PATTERN_MATCHING.zh-CN.md）；仍没有同名词的 enum 类型
  消歧、struct 模式或字面量模式；
- 内存由编译器/生成的 LLVM helper 管理（P0 后无 C runtime）；所有权/可变性的**第一切片**已经实现（见
  [OWNERSHIP.zh-CN.md](OWNERSHIP.zh-CN.md)）：结构性 Copy 分类、`Array` 的
  move 与 use-after-move 拒绝、调用参数的共享/可变借用与别名限制、根绑定的
  可变性。引用类型、显式生命周期与析构尚未实现。

## 2. 必须补齐的语言语义

### 泛型与约束

**状态（2026-12 第一切片）**：已实现真正的类型参数、`trait` 约束与静态
单态化；函数与 struct 可带类型参数，`impl` 提供约束证据，泛型体里的
`T.method(...)` 表示约束要求的操作。语法、实现、诊断与明确的缺口见
[GENERICS.zh-CN.md](GENERICS.zh-CN.md)。

- 泛型必须是真正的类型参数，不是把名字改写成几个固定槽；——本切片已满足
  （模板按类型实参克隆，不限制可实例化类型）。
- 函数/struct/enum 都能带参数；约束用独立接口/能力集合描述，不能靠
  “和 int 半兼容”的特判；——函数/struct 与 trait/impl 约束已落地；
  **泛型 enum 仍未支持**（parser 接受形状、语义层拒绝并报错）。
- 后端不能把任意类型擦成机器整数；需要单态化或等价的静态实例化；——已满足
  （resolve 之前完成单态化，解释器与 LLVM 运行同一批具体克隆）。
- 泛型集合与字符串的 API 必须基于泛型，不得维护一份份固定容量玩具类型。
  ——新增 `std.collections` 的泛型 `Box[T]`、`Pair[A, B]` 与受约束的
  `max_of` / `min_of`；它们是值容器，growable 集合与字符串泛型 API 仍未完成。

仍未完成（不在第一切片内）：类型实参推断、泛型 enum、泛型方法、trait 对象/
动态分派、默认方法体、关联类型、const 泛型（数组长度仍是整数字面量）、
泛型 `impl`。详见 [GENERICS.zh-CN.md](GENERICS.zh-CN.md) 第 7 节。

### 闭包、迭代器与模式

- 闭包有明确的参数/返回类型和捕获方式（值、可变引用、独占）；
- 迭代器协议要能驱动 for-in，而不是只靠 range/slice 的下标循环；
- match 已支持嵌套 enum payload 模式、顶层 or 模式、guard 与穷尽/可达性
  检查；仍缺按类型消歧的同名 variant、struct 模式与字面量模式；非穷尽
  match 是类型错误。

### Result、空值与错误传播

- Result 是库级 variant 类型，不是用 -1/panic 冒充的通道；
- `expr?` 只允许在返回兼容 Result/Option 的函数中使用，并显式降级为
  提前返回错误；不得隐藏 unwrap 或丢弃错误；
- 可空性由类型决定：普通 T 不能装空值；需要空值必须通过 Option/Result
  表达；
- 错误传播在解释器和 LLVM 后端必须有同一套求值顺序与副作用规则。

### 所有权、生命周期与可变性

**已实现的第一切片**（规则、诊断与边界见 [OWNERSHIP.zh-CN.md](OWNERSHIP.zh-CN.md)）：

- 结构性 Copy 分类：标量、函数值、字段全 Copy 的 struct、payload 全 Copy 的
  enum 是 Copy；`Array[T, N]` 是拥有句柄，永远不是 Copy；
- 非 Copy 绑定在消费位置（绑定初始化、赋值右侧、`return`、数组字面量元素、
  构造参数）被移动，之后任何使用都是 `use of moved value` 安全错误；已移动的
  `mut` 绑定可以由赋值重新初始化；
- 函数参数是借用：非 `mut` 共享、`mut` 可变；一次调用中同一非 Copy 绑定不能
  被可变借用两次，也不能同时被可变借用和共享借用；`mut self` 接收者是根绑定
  的可变借用；
- 字段/元素写入与 `mut self` 调用按**根绑定**检查 `mut`；
- 移动状态按帧槽记录，`if` 取两路并集，循环体检查两次以发现第二次迭代的
  use-after-move。

仍然缺失（同一节的要求，未实现）：

- 值默认按值移动/复制规则处理，引用（共享/独占）必须显式——**没有引用类型**，
  没有 `&T` / `&mut T`，没有显式生命周期标注，没有返回引用的规则；
- 变量 mutability、借用冲突和生命周期由前端拒绝，不交给 C 编译器或
  运行时“恰好能跑”——**已做**（第一切片）；
- struct 字段、数组元素、闭包捕获共用同一套所有权规则——字段/元素写入已按
  根绑定检查，闭包捕获还没有；
- 值语义和地址稳定性必须写进规范，不能以某后端 ABI 反推语言行为——值语义
  与 Copy 分类已写进 OWNERSHIP 文档；地址稳定性仍由运行时 arena 决定；
- 没有析构 / `Drop`，没有部分移动，没有 `Send`/`Sync`。

### 并发与 FFI

- 并发模型的 Send/Sync 能力与内存归属要在类型层检查；不能只提供互斥
  包装器而忽略跨线程共享；
- 不安全的 C ABI 调用集中在显式的 extern 边界，普通代码不可隐式降级
  到 C 语义；
- 自研 C runtime 删除到只剩 OS/链接 ABI 适配，并独立审计每个导出符号。

当前切片只落地显式同步原语：`std.sync` 的互斥锁、条件变量和有界 word 通道
有真实等待/通知语义，但 `Mutex`/`Condvar` 是 Copy typed handle 且公开
`to_word`/`from_word`（不安全的手工跨线程契约），channel 仍是 `int` token，
`std.thread` 仅 `(int) -> None` 单字入口、typed handle 无法跨线程；`mem` 仍能
绕过锁访问地址。编译器尚未实现 `Send`/`Sync`、RAII/所有权/生命周期；
task-13 的显式 `unsafe` 能力已落地，但仍是词法 `unsafe` 上下文 + 人工契约，
不是 capability/句柄生命周期系统，也没有通用函数回调检查。因此上述并发/FFI
条款仍没有完成：`std.sync`/`std.thread` 由 **task-38** 重做，完整内存/借用
模型由 **task-25** 承担（暂停未完成；安全 `&T`/`&mut T`、NLL/生命周期、
`Drop`/部分移动缺失；typed raw pointers 仅标量 pointee、无 provenance，
越界/悬垂/双重释放仍 UB 未检测；安全 `std.mem` 仍暴露裸 `int` 地址；
数组/`str`/`bytes` 切片视图缺失，只有 `str` 的 `s[a:b]`/`s[a:]`）。task-25/38
完成前不得声称比 Rust 安全或生产成熟；实现说明见
[CONCURRENCY_MODEL.zh-CN.md](CONCURRENCY_MODEL.zh-CN.md)、
[MEMORY_MODEL.zh-CN.md](MEMORY_MODEL.zh-CN.md)。

## 3. 实施顺序

1. 先完成并验证模块语义，清除旧语义的隐式全局解析；
2. 泛型/约束与 Result/Option/`?` 的类型检查；
3. 闭包捕获、迭代器、完整模式匹配；
4. 所有权/生命周期/可变性，同时统一解释器、checker 与 LLVM 后端规则；
5. 并发与最小 FFI；
6. 最后按成熟 API 重做 stdlib 与 runtime self-host。

在 1-5 的语义规则没有跨引擎一致之前，不再加玩具式 stdlib 快捷 API。

## 4. 已落地的第一个切片（部分完成）

见 [RESULT_OPTION_SLICE.zh-CN.md](RESULT_OPTION_SLICE.zh-CN.md)：实现了内置
`Option[T]` / `Result[T, E]` 的按实例化物化（合成普通枚举）、限定构造器
与模式 `Option.Some` / `Option.None` / `Result.Ok` / `Result.Err`、枚举
穷尽性检查对这两个类型的覆盖，以及后置 `expr?` 在解释器与 LLVM 后端的
早返回传播（成功取 payload，失败返回同族失败的变体；`Result` 要求错误
类型相同，`Option`/`Result` 各自族内可用）。`?` 在带 `defer`/`errdefer`
的函数里暂被拒绝，直到两种执行器都能在早返回时运行清理。

这**不是**泛型的完成：用户自定义泛型 `struct`/`enum`/`def`、类型参数
推断、约束/trait、闭包/迭代器、所有权/生命周期、异步类型化等仍未实现；
第 2 节里其余条目继续有效。
