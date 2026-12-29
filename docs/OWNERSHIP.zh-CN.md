# Vela 所有权、可变性与生命周期（第一切片）

本文描述**当前代码树已经实现**的所有权规则。它是前端规则：解释器和 LLVM
后端都在同一个检查器之后运行，所以一条规则拒绝的程序在两条执行路径上被同一
条诊断拒绝，一条规则接受的程序在两条路径上含义相同。规则由
`compiler/pkgs/sema/src/check_own.vel`（及 `checker.vel` 的 ownership 调用点）
实现，测试在
`tests/cases/core/own_*.vel` 与 `tests/cases/core/check_cases/own_*.vel`。

这不是完整的借用检查器。第 6 节列出明确没有做的部分。

## 1. Copy 分类

一个类型是 **Copy** 当且仅当复制它的值只是复制它的表示：

- 标量：`int`、`i32`、`u8`、`float`、`f32`、`bool`、`str`、`None`；
- 函数值；
- 所有字段都是 Copy 的 `struct`；
- 所有 variant 的 payload 字段都是 Copy 的 `enum`；
- **`Array[T, N]` 永远不是 Copy**：它是拥有堆存储的句柄。

分类是结构性的（`ck_is_copy_packed` 递归读字段表），所以一个将来含有非 Copy
字段的 struct 会自动变成非 Copy，不需要在声明处写标记。当前语言不允许数组
作为 struct 字段或 enum payload，因此今天唯一的非 Copy 类型是 `Array`；所有
现有 struct / enum 都是 Copy，值语义（赋值即复制）保持不变。

## 2. Move

一个非 Copy 绑定在**消费位置**作为值使用时被移动（moved）：

- 新绑定的初始化式：`mut b: Array[int, 3] = a`；
- 赋值的右侧：`a = b`（`a` 必须是已移动的 `mut` 绑定，见第 4 节）；
- `return` 的值；
- 数组字面量的元素；
- struct 构造 / enum variant 构造的参数。

移动之后该绑定**死亡**：任何使用——读、下标、取字段、调用方法、作为参数传递、
再次移动——都是安全错误：

```
vela: safety error: use of moved value 'a': its value was moved earlier; give a `mut` binding a new value with an assignment before using it again
  at tests/cases/core/check_cases/own_use_after_move.vel:5
```

移动是静态事实，运行时不需要清零源单元：源绑定在重新初始化之前不能再被
读到。解释器与 LLVM 后端对 `mut b: Array[...] = a` 的实现都是复制句柄
（指针 + 长度），不分配新存储。

**不能从字段或数组元素里移出**：`x.f` 或 `a[i]` 出现在消费位置而类型非 Copy
时被拒绝（`cannot move out of a field` / `cannot move out of an array element`）。
部分移动（partial move）不在这一切片里。

**不能从参数里移出**：参数不是拥有值。`def f(a: Array[...]) { mut b = a }`、在
lambda 中按值捕获一个数组参数、把参数作为 `return` / 构造实参等消费位置的值，
都会被拒绝：

```
vela: safety error: cannot move out of borrowed parameter 'a': a parameter is a borrow, not an owned value
  at tests/cases/core/check_cases/own_move_param.vel:5
```

否则一个非 `mut` 参数可以先把调用者的句柄移进 `mut` 局部绑定，再通过该局部
绑定改写调用者的数组，参数借用就失去意义。

## 3. 借用（函数参数）

非 Copy 实参传给函数时**不移交所有权**：它按借用传递，调用返回后实参仍然
可用；参数本身不允许被移出（见第 2 节）。所以 `bump(a)` 之后 `a` 仍然可用，
`sum2(a, a)`（两个非 `mut` 参数读取同一数组）合法。一次调用中同一个绑定不能
被 `mut` 借用两次，也不能同时被 `mut` 借用和非 `mut` 借用：

```
vela: safety error: cannot borrow 'a' as mutable because it is also borrowed by another argument of this call
  at tests/cases/core/check_cases/own_borrow_alias.vel:8
```

规则只看**非 Copy** 的实参：Copy 实参在调用前已经被求值成自己的值，读
`cx.pos` 同时传 `mut cx` 不构成别名（编译器自己的
`push_tok(tk, cx, 46, cx.pos, ...)` 就是这种形状）。`mut self` 方法的接收者
是对接收者根绑定的可变借用，所以 `s.bump(s)` 在 `s` 非 Copy 时被拒绝。

**这里的“借用”不是 Rust 式独占借用。** Vela 既有的 `mut` 是“本函数是否可写
这个绑定”的权限，不是调用者的独占许可：非 `mut` 绑定仍可传给 `mut` 参数，
非 `mut` 参数也可以再传给另一个函数的 `mut` 参数（既有语义由
`mut_parameter_needs_no_mut_argument` 固定）。因此被调函数可经这种下传改写
调用者的数组，调用者若要求数组不被改写，就不能把它的句柄交给会继续下传的
路径。本切片只保证上列两条：非 Copy 参数不能被移出；单次直接调用的非 Copy
实参别名检查。它不是完整的借用检查器（见第 6 节）。

## 4. 可变性与重新初始化

写一个字段或数组元素是写它的**根绑定**：

- `o.w.l.x = 7` 需要 `o` 是 `mut`（`cannot write to a field of 'o': it was not declared mut`）；
- `o.inner.bump()`（`mut self` 方法）需要 `o` 是 `mut`（`cannot call the mut self method 'bump': the receiver was not declared mut`）；
- `a[i] = v` 需要 `a` 是 `mut`（`cannot write to elements of 'a': the array is not mutable`）。

数组绑定是固定存储，不能随意重新绑定（`cannot rebind array 'a'`）。**已移动的
`mut` 绑定是例外**：赋值是一次重新初始化，右侧被消费，绑定重新变为存活：

```vela
mut a: Array[int, 3] = [1, 2, 3]
mut b: Array[int, 3] = a     # a 被移动
b[0] = 10
a = b                        # a 重新初始化，b 被移动
print(a[0])                  # 10
```

对仍然存活的数组绑定赋值仍按旧规则拒绝。非 `mut` 绑定永远不能被赋值。

重新初始化的右侧必须是**另一个数组绑定的名字**：两个执行器都只实现句柄转移
（加载指针、存入目标槽），不把新分配的数组字面量装进已存在的绑定。因此
`a = [4, 5, 6]`（即使 `a` 已移动）被前端以普通安全诊断拒绝：

```
vela: safety error: an array assignment needs another array binding name
  at tests/cases/core/check_cases/own_array_literal_reinit.vel:7
```

## 5. 控制流合并

移动状态按函数的帧槽（`FT_NLOCAL` 个槽）记录，而不是按名字：内层块里的移动
在块结束后仍然有效，内层块里遮蔽声明的同名绑定是另一个槽。

- `if`：两条路径分别检查，之后一个绑定只要在**任一路径**上被移动就算已移动；
  在两条路径上都重新初始化则算存活。
- `while` / `for`：循环体检查两次——第二次从第一次结束时的状态开始——所以
  第一次迭代移动的值在第二次迭代被使用时会被发现；循环结束后取进入状态与
  循环体结束状态的并集（循环可能一次都不执行）。
- `match`：每个 arm 从进入状态开始检查，结果取并集。arm 记录是复合模式布局
  （kind 38：a=模式根，b=guard，c=绑定链，d=体首）；模式树（49 绑定 / 47 通配 /
  50 or）里的每个绑定节点都是该 arm 体内的存活槽，guard 与 arm 体在绑定可见之后
  检查。
- `lambda`：lambda 表达式在创建闭包时按值捕获其函数体引用到的外层绑定。Copy
  捕获是复制；非 Copy 捕获（今天的 `Array`）把值移入闭包（源绑定随即已移动，
  之后再使用是 use-after-move）；捕获数组参数则按“不能从参数移出”拒绝。lambda
  的函数体是独立的函数记录，按普通函数接受同一套所有权检查（包括只有表达式体
  的 lambda）。

这是保守的（可能拒绝一些其实安全的程序）。它检查移动、根绑定可变性和单次
直接调用的别名，不是完整借用检查器，不能当作整个语言的内存安全证明。

## 6. 明确没有做的部分

- 没有引用类型（`&T` / `&mut T`），没有显式生命周期标注，没有返回引用的规则；
  借用只存在于一次调用的参数上。数组不能从函数返回（既有规则）。
- 没有析构 / `Drop`，没有移动后的运行时清理。
- 没有部分移动；不能从字段或数组元素移出。
- 没有 struct 含数组字段（既有规则），所以今天 struct / enum 全是 Copy；
  Copy 分类已经按结构写好，允许数组字段时会自动生效。
- 闭包捕获按值：Copy 捕获复制，非 Copy（数组）捕获移动；没有可变引用捕获，
  没有迭代器 / `Send` / `Sync` 的所有权规则。
- 没有独占借用/共享只读借用：`mut` 仍可经非 `mut` 实参或非 `mut` 参数下传给
  另一个 `mut` 参数并改写调用者存储；单次调用别名检查不跨越被调函数。
- 没有两阶段借用：`f(a, a)` 在任一参数为 `mut` 时被拒绝，即使两次借用并不
  重叠。
- 没有 NLL 式的借用结束分析：借用在调用返回时结束，这是唯一的借用范围。

## 7. 诊断一览

| 规则 | 诊断 |
| --- | --- |
| 使用已移动的值 | `use of moved value 'a': its value was moved earlier; give a mut binding a new value with an assignment before using it again` |
| 可变借用与另一实参别名 | `cannot borrow 'a' as mutable because it is also borrowed by another argument of this call` |
| 从字段移出 | `cannot move out of a field: move the whole value, or copy the field into a binding first` |
| 从元素移出 | `cannot move out of an array element: move the whole array, or copy the element into a binding first` |
| 从参数移出（初始化、捕获等消费位置） | `cannot move out of borrowed parameter 'a': a parameter is a borrow, not an owned value` |
| 写非 `mut` 根绑定的字段 | `cannot write to a field of 'o': it was not declared mut` |
| 在非 `mut` 根绑定上调用 `mut self` 方法 | `cannot call the mut self method 'bump': the receiver was not declared mut` |
| 重新绑定存活的数组 | `cannot rebind array 'a'` |
| 数组重新初始化的右侧不是数组绑定名 | `an array assignment needs another array binding name` |
