# Vela 所有权、可变性与生命周期（第一切片）

本文描述**当前代码树已经实现**的所有权规则。它是前端规则：解释器和 LLVM
后端都在同一个检查器之后运行，所以一条规则拒绝的程序在两条执行路径上被同一
条诊断拒绝，一条规则接受的程序在两条路径上含义相同。规则由
`compiler/pkgs/sema/src/check_own.vel`（及 `checker.vel` 的 ownership 调用点）
实现，测试在
`tests/cases/core/own_*.vel` 与 `tests/cases/core/check_cases/own_*.vel`。

这不是完整的借用检查器。第 4 节描述 `&T` / `&mut T` 安全引用与借用检查
（第一切片 + 返回引用/重借用/方法调用扩展）；第 7 节列出明确没有做的部分。

## 1. Copy 分类

一个类型是 **Copy** 当且仅当复制它的值只是复制它的表示：

- 标量：`int`、`i32`、`u8`、`float`、`f32`、`bool`、`str`、`None`；
- 函数值；
- 所有字段都是 Copy 的 `struct`；
- 所有 variant 的 payload 字段都是 Copy 的 `enum`；
- 安全引用：`&T` 是 Copy（共享引用的副本仍然只是共享借用），`&mut T`
  **不是** Copy（独占引用移动语义，见第 4 节）；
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

## 4. 安全引用 `&T` / `&mut T` 与借用检查（team/safe-refs + team/safe-refs2）

本切片新增安全引用类型、取借用（`&place` / `&mut place`）与解引用
（`*r` / `*r = v` / `(*r).field` / `(*r)[i]`）表达式，以及一个保守但健全的
借用检查器。规则全部在共享前端（`compiler/pkgs/sema/src/check_own.vel` 的
`ck_own_*`、`checker.vel`、`check_helpers.vel`）里实现；被接受的程序在解释器
和 LLVM 两条路径上含义相同。

### 4.1 语法与类型

- 类型位置：`&T`（共享、只读）与 `&mut T`（独占、可写）。`T` 可以是标量、
  `str`、struct、enum、`Array[T, N]` 或函数值。**嵌套引用**（`&&T`、
  `&mut &T` 等）、`Array[&T, N]`、`Option[&T]` / `Result[&T, E]` /
  `Future[&T]`、函数类型 `(&T) -> U` 中的引用、以及泛型类型实参中的引用都在
  解析期拒绝；struct 字段与 enum payload 的引用类型在类型注册时拒绝；函数
  返回类型是引用时在检查器拒绝。
- 表达式：前缀 `&place` 与 `&mut place` 是借用（节点 kind 63），前缀 `*r`
  是解引用（节点 kind 64）。`&` 仍只在**前缀位置**是借用：两个操作数之间的
  `&` 仍是按位与（`a & b` 是按位与，`a & &b` 是按位与一个借用）。`*` 仍只在
  **前缀位置**是解引用：两个操作数之间的 `*` 仍是乘法（`a * *r` 是
  `a * (*r)`）。`*` 的优先级与 Rust 一致：`*r.f` 是 `*(r.f)`，`(*r).f` 是
  pointee 的字段，`*r + 1` 是 `(*r) + 1`。
- 解引用只接受**引用绑定名**（局部或参数）：`*r` 中的 `r` 必须是 `&T` /
  `&mut T` 类型的局部或参数绑定；`*(f())`、`*&x`、`**r` 都拒绝。引用不能被
  存入聚合值，也不能在解引用前被复制到别处；引用可以由函数返回（见 4.2 的
  生命周期规则），但调用结果必须先绑定到引用绑定（或作为实参传给另一个函数）
  才能解引用。
- `*r` 是读取 pointee 的表达式；`*r = v` 是写语句（只允许 `&mut T`）。
  `(*r).field` 可读可写（写仅 `&mut T`）；`(*r)[i]` 可读可写（写仅
  `&mut T`，仅写元素，不整体替换数组）；`*r = v` 整体写入对 struct / enum /
  标量成立，对 `Array` 整体赋值明确拒绝。数值 pointee 支持 `*r += v`
  （`-=`、`*=`、`/=` 等同样走复合赋值检查）。`&*r` / `&mut *r`（以及
  `&(*r).f`、`&(*r)[i]`）是对引用的**重借用**：`&mut *r` 要求 `r: &mut T`。
  `(*r).m()` 与自动解引用 `r.m()` 可调用 pointee struct 的方法（`mut self`
  仍要求可变引用，对 `&T` 调用 `mut self` 拒绝）。字段读取的自动解引用
  （`r.x`）仍不支持，请写 `(*r).x`。
- 绑定/参数：`r: &T = &x`、`r: &mut T = &mut x`。引用绑定不能声明为 `mut`
  （本切片不实现引用重新绑定），引用参数也不能写 `mut`。引用绑定必须由
  `&place` / `&mut place`（含重借用）、返回引用的函数调用（其生命周期实参
  必须能追溯）、或另一个引用绑定直接初始化；`if` 条件表达式等可能携带临时
  借用的初始化形式被拒绝。
- 返回引用：`def f(r: &T) -> &T` / `-> &mut T` 仅当函数**恰好一个**引用参数
  时允许（单输入引用生命周期省略：返回引用的生命周期就是这个参数的生命周期）。
  没有引用参数、或有多个引用参数而无显式生命周期标注（本切片没有 `'a` 语法）
  时在函数定义处拒绝；方法不能返回引用。返回表达式必须可追溯到这个引用参数：
  直接返回该参数 `return r`、返回它的重借用 `return &*r` / `return &mut *r` /
  `return &(*r).f`、或返回由它作生命周期实参的调用 `return g(r)`；返回局部
  `&x`、按值参数 `&x`、临时借用或与参数无关的引用报“not derived from the
  reference parameter”。`&T` 与 `&mut T` 仍不互相转换（`def bad(r: &int) ->
  &mut int { return r }` 是类型错误）。
- 实参与返回值：`&mut T` 传给函数参数会**移动**该引用绑定（`&mut` 不是 Copy，
  之后再用是 use-after-move）；`&T` 是 Copy。`&mut T` 不满足 `&T`，`&T` 也
  不满足 `&mut T`：引用类型不协变、不隐式转换，实参与形参的 packed 引用类型
  必须逐位相同。
- 带引用参数的函数不是一等值（不能赋给函数类型变量或作为值传递），只能直接
  调用；lambda 不能有引用参数。`async def` 的参数/返回值仍只允许 concrete
  类型，因此引用参数被拒绝；闭包不能捕获引用。

### 4.2 借用规则（保守活跃区间，不是 NLL）

借用检查按**函数帧槽**记录两张位图：共享借用位与可变借用位。根绑定：
`a`、`a[i]`、`a.f` 的借用都记在根绑定 `a` 的槽上（根绑定粒度、保守）。

1. `&place` / `&mut place` 的 `place` 必须是变量、参数、struct 字段或数组元素
   （可嵌套，如 `a[i].f`），且根绑定是局部或参数；字面量、临时值、`*r` 形式
   的 place 都拒绝。
2. `&mut place` 要求根绑定声明为 `mut`（`mut` 参数也算）。
3. 共享借用可以与其它共享借用并存（同一根上多个 `&T` 允许）。
4. 可变借用独占：根上已有任何共享借用或可变借用时再取 `&mut` 拒绝；根上已有
   可变借用时再取 `&T` 拒绝。
5. 借用存活期间根绑定不能写、不能移动（非 Copy 值按值使用）、不能再借用；
   `&T` 存活时**只读**访问允许（读 Copy 值、读字段/元素、把非 Copy 值按共享
   参数传给函数），对根绑定字段/元素的写入同样拒绝；`&mut` 存活时根绑定的
   读、写、移动、再借用都拒绝。
6. 一次调用实参列表里的借用冲突由上述规则自然覆盖：`f(&mut x, &x)`（先可变
   后共享）、`f(&x, &mut x)`（先共享后可变）、`f(&mut x, &mut x)` 都拒绝；
   `f(&x, &x)` 以及传入两个共享引用绑定 `f(r, s)` 允许。把非 Copy 根绑定传给
   `mut` 参数时，若根上已有共享或可变借用也拒绝（`ck_own_alias`）；带
   `mut self` 接收者的方法同理。
7. 借用存活区间是**词法**的：作为调用实参/构造实参等出现的 `&place` 是临时
   借用，到所在**语句**结束即释放（因此 `f(&mut x); print(x)` 合法）；直接
   初始化引用绑定的借用被提升为**块级生命周期**：从声明语句之后直到声明它的
   块结束（`ck_own_body` 在块出口恢复）。不做 NLL/最后使用分析：
   `r: &mut int = &mut x` 之后整个块内 `x` 都不能被直接访问（读值要通过
   `*r`；要在块外读 `x`，把引用放进内层块，或用临时借用作为函数实参）。
8. 从 `*r` 移出非 Copy 值拒绝（`*r` 产生的是借用不是所有权值）；`&T` 存在时
   按值移动根绑定拒绝；`&mut` 存在时读、写、移动根绑定都拒绝。
9. 闭包按值捕获：捕获一个引用被拒绝；捕获时根绑定被可变借用、或（非 Copy
   移动）被借用也被拒绝。
10. 被接受的程序中引用的 pointee 是调用栈上（或调用方存储中）的局部、参数、
    字段或元素；引用只向下传参或由“单输入引用”函数返回，并只在其词法区间内
    被使用：不把引用放入 struct/数组/enum/闭包/全局、不捕获引用、不产生指向
    已释放存储的引用。
11. 返回引用的调用点：结果引用的借用绑定到被调函数**唯一引用形参对应的实参**。
    `f(&mut x)` 的临时借用覆盖所在语句；`r: &mut int = f(&mut x)` 把 `x` 的
    可变借用提升到 `r` 的块；`r: &int = f(&mut *q)` 把 `q` 的重借用（共享或
    可变，取决于实参）提升到 `r` 的块；`f(r)` 传入的引用绑定按 Copy/Move
    规则复制（`&T`）或移动（`&mut T`），其 owner 借用仍由原声明/调用方覆盖。
    调用结果作为临时实参继续下传（`g(f(&mut x))`）时借用只在该语句内有效；
    冲突（如 `h(f(&mut x), &mut x)`）照常被实参借用规则拒绝。
12. 重借用：`&*r` / `&mut *r` / `&(*r).f` / `&(*r)[i]` 把借用记在引用绑定 `r`
    自己的槽上。共享重借 `&*r` 与其它共享重借并存，期间通过 `r` 读 pointee
    允许，而写 `*r` / `(*r).f` / `(*r)[i]` / `*r += v`、调用 `mut self` 方法、
    对 `r` 再取 `&mut *r` 都拒绝；可变重借 `&mut *r` 独占 `r`：期间 `r`
    不能读、写、移动或再重借。作为实参的 `h(&mut *r)` 是语句级临时重借，
    调用返回后同一块内可继续使用 `r`；存进引用绑定
    `s: &mut int = &mut *r` 则重借存活到 `s` 的块结束。

### 4.3 Copy/Move

- `&T` 是 Copy；`&mut T` 不是 Copy（`ck_is_copy_packed` 对 `K_REF` 按
  mutability 返回）。
- 初始化或赋值右侧的 `&mut` 引用名字会移动该绑定；之后使用报 use-after-move。
  `&T` 复制。
- 引用不能成为 struct 字段或 enum payload，因此它们不会改变现有聚合值的
  Copy 分类。

### 4.4 与 raw pointer / unsafe 的交互

`&T` / `&mut T` 与 `*const T` / `*mut T` 是彼此独立的类型：本切片**不提供**
`&mut T → *mut T`、`&T → *const T` 及反向转换；`ptr_cast` 仍只处理指针，把
引用传给 raw pointer 参数是类型错误。`&*p` / `&mut *p`（对 raw pointer 或
对引用）也不可用，因为 `*p` 不是本切片支持的 place。`unsafe` 块内的
raw-pointer 原语不受影响：安全引用不保护 `ptr_addr_of*` 这类 unsafe-only 的
原始操作，从安全引用到 raw pointer 目前必须重新取地址（unsafe 责任）。

### 4.5 两个执行路径

- **解释器**：引用是 `K_REF` cell，A 字是编码的 place。局部/参数/struct 字段/
  `Array[S, N]` 元素直接是 `mem` cell 下标；标量数组元素是
  `-(1 + kind * 67108864 + 池下标)` 的负编码（`ipool`/`fpool`/`bpool`）；
  `Array[S, N]` 元素同样是负编码，kind 为 `K_AX`、偏移为首个字段 cell。
  `ref_read` / `ref_write` 按静态 pointee packed 类型读写；`*r = v` 写目标
  cell/池，owner 立即读到新值。`&*r` / `&mut *r` 在 `place_addr` 里复用源引用
  cell 的编码；`ref_read` 对 struct pointee 结果别名目标字段 cell（`*r` 读与
  `(*r).f`、`mut self` 方法写回都走同一存储）；引用接收者的方法调用在
  `call_method` 里自动解引用。
- **LLVM**：引用是 `ptr`；`&place` 复用 `ll_ptr_addr_of`（名字/字段/带边界
  检查的数组元素地址），`*r` 用 `ll_ptr_load_value`，`*r = v` 用
  `ll_ptr_store_pk`；`(*r).field`、`(*r)[i]` 复用同一套字段/元素地址
  lowering。`&*r` / `&mut *r` 取源引用的指针值；`*r += v` 通过指针读写；
  `(*r).bump()` 的 `mut self` 接收者直接传源引用的指针（不是聚合副本），
  `r.bump()` 的接收者指针就是 pointee 地址；返回引用的函数返回 `ptr`。
  引用参数与局部都是 `ptr` 值，不复制 pointee。
- 两引擎共享同一套检查规则（拒绝都发生在 check 阶段）；正的 `run` 用例同时被
  解释执行和编译执行并比对输出。

### 4.6 明确不在本切片内

- 没有 NLL/最后使用分析、没有显式生命周期参数/标注（`'a`）、没有多输入引用的
  生命周期消歧；只有“单输入引用”省略规则 + 根绑定粒度位图 + 块/语句词法作用域。
- 方法不能返回引用；不把引用存入 struct/enum/数组/闭包、不捕获引用、不支持
  引用字段、泛型引用、函数类型中的引用、嵌套引用；没有 `&T → &mut T` 或
  `&mut T → &T` 转换。
- 不支持 `mut` 引用重新绑定、不支持对引用整体赋数组、不支持非数值 pointee 的
  复合赋值（`*r += v` 仅数值）、不支持字段读取的自动解引用（`r.x`）、不支持
  对调用返回值直接解引用（`*f(&x)`，先绑定到引用绑定）。
- 借用检查是**根绑定粒度**的：`&mut s.a` 与 `&s.b` 视为冲突，`&mut a[0]` 与
  `&mut a[1]` 也视为冲突，会拒绝不少其实安全的程序。
- 引用只在下传调用中有意义：被调函数不能把引用返回或存起来；不存在跨线程/异步
  的引用（`Send` / `Sync` 规则未做）。`&T` / `&mut T` 与 raw pointer、`unsafe`、
  FFI 之间没有转换。
- 没有 `Drop`、部分移动、未初始化分析；借用检查不替代运行时 UB 责任（safe
  代码仍可能通过旧 `std.mem` 裸 `int` 地址 API 或 unsafe 代码制造 UB）。
- 既有 `mut` 参数 / `mut self` 语义保持不变（`mut` 不是调用方独占许可）；
  安全引用检查是叠加在既有 move / 可变性规则之上的保守规则。

## 5. 可变性与重新初始化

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

## 6. 控制流合并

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

## 7. 明确没有做的部分

- 安全引用 `&T` / `&mut T` 与借用检查的第一切片见第 4 节；它仍不是完整生命周期
  系统：没有 NLL、显式生命周期标注、返回引用、引用字段/聚合存储/闭包捕获、
  重借用、引用与 raw pointer 互转。数组不能从函数返回（既有规则）。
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

## 8. 诊断一览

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
| 借用临时值/字面量 | `cannot borrow a temporary value: `&` and `&mut` take a place -- a variable, a parameter, a struct field or an array element` |
| 非 mut 根绑定取 `&mut` | `cannot borrow 'x' as mutable: it was not declared mut` |
| 共享借用与可变借用冲突 | `cannot borrow 'x' as mutable because it is already mutably borrowed` / `cannot borrow 'x' as mutable because it is already borrowed as shared` |
| 可变借用与共享借用冲突 | `cannot borrow 'x' as shared because it is already mutably borrowed` |
| 借用期间写/移动 owner | `cannot assign to 'x' because it is borrowed` / `cannot move 'x' because it is borrowed` |
| 可变借用期间访问 owner | `cannot read 'x' because it is mutably borrowed` / `cannot move 'x' because it is mutably borrowed` |
| 通过 `&T` 写 | `cannot write through a shared reference `&T`: only `&mut T` permits writing through it` |
| 从引用移出 | `cannot move out of a reference: `*r` yields a borrow, not an owned value; copy the value into a binding first` |
| 返回引用 | `returning a reference is not supported in this slice: a reference may only point into storage that outlives it, and this slice has no return-borrow rules` |
| 借用参数 mut/临时值 | `cannot borrow a temporary value: ...` / `borrowing through a dereference (`&*r` / `&mut *r`) is not supported in this slice: ...` |
| 引用类型不匹配 | `this expression has type &mut int, but &int is expected here` |
| 返回引用缺少来源/多引用参数 | `a function returning a reference needs a reference parameter to derive the reference's lifetime from: this function takes none` / `a function returning a reference with more than one reference parameter needs explicit lifetime annotations, which this slice does not have: keep a single reference parameter` |
| 返回的引用不来自引用参数 | `cannot return a reference that is not derived from the reference parameter 'r': a local, a by-value parameter, or a temporary cannot be returned` |
| 方法返回引用 | `a method returning a reference is not supported in this slice: write a free function that takes the receiver as a reference parameter` |
| 重借用冲突 | `cannot reborrow 'r' as mutable because it is already mutably borrowed` / `cannot mutably reborrow through the shared reference 'r': &mut *r needs r to be &mut T` / `cannot write through 'r' because it is borrowed as shared (a shared reborrow is alive)` |
| 通过共享引用调用 `mut self` | `cannot call the mut self method 'bump' through a shared reference &T` / `cannot call the mut self method 'bump': the receiver is a shared reference &T` |
