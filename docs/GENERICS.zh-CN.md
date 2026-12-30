# Vela 泛型与 trait 约束（第一切片）

本文记录本次落地的泛型/约束切片的**真实语义**、实现位置、诊断与明确的缺口。
它不是远景提案：[TYPE_SYSTEM_AUDIT.zh-CN.md](TYPE_SYSTEM_AUDIT.zh-CN.md) 里
"泛型与约束"一节的剩余条目仍按审计原文计算，本文只覆盖已经能用、能编译、
能跑、能被测试钉住的部分。

> 实现位置说明（main `6590f11`，2026-12-30）：本文 "compiler/src" 路径是
> 切片落地时的历史记录；当前编译器为 `compiler/vela.pkg` 的 **9 包、40 个库
> 模块** workspace（core、lexer、syntax、sema、interp、llvm_shim、llvm_sys、
> llvm_backend、driver；当前验证 570/0（1,010 captures）、fixpoint 54,736,467、
> 1,281 tracked files；历史：`c79dbc7` 时为 546/0、974 captures、54,242,435、
> 1,232 tracked），泛型代码在 `compiler/pkgs/sema/src/generics.vel`，其余
> 对应 `core`、`syntax`、`sema`、`llvm_backend` 等包；见
> [COMPILER_ARCHITECTURE.zh-CN.md](COMPILER_ARCHITECTURE.zh-CN.md)。
> 语义与缺口结论不变；完整语言设计基线（含泛型 trait 完整形态）已由 task-40
> 产出（`7a21b21`，`docs/LANGUAGE_DESIGN_BASELINE.zh-CN.md`：11 域 241 条机制、
> P0 42/P1 140/P2 59、19 个提案），泛型 enum/method、trait object、关联类型、
> const 泛型、泛型 impl 等仍缺。

## 0. 一句话概括

- 泛型是**真的类型参数**：`def max_of[T: Ordered](a: T, b: T) -> T` 与
  `struct Box[T] { value: T }` 声明一次，使用处写具体类型实参
  （`max_of[int](3, 9)`、`Box[int]`、`Box[Box[int]]`）。
- 约束是**独立的 trait 声明 + impl**：`trait Ordered { def lt(a: Self, b: Self) -> bool }`
  描述多态代码需要的能力，`impl Ordered for int { ... }` 给出某个具体类型的证据。
- 实现是**静态单态化**（monomorphization）：在 resolver 之前，模板 + 具体类型实参
  克隆成普通的 `max$int` / `Box$int` 顶层声明，后续 resolver、checker、解释器、
  LLVM 后端看到的都是普通 Vela 程序。没有装箱、类型擦除、虚表或固定类型槽。
- 泛型体内通过类型参数调用约束要求的方法：`T.lt(a, b)`。实例化时它被改写成
  对应 `impl` 的具体函数调用（`Ordered$int$lt(a, b)` 的等价 mangled 名称）。
- 标准库新增了第一个泛型模块 `std.collections`（`Box[T]`、`Pair[A, B]`、
  `Ordered`、`max_of`/`min_of`、`identity`），见第 5 节。

## 1. 表面语法

### 1.1 泛型函数

```vela
def identity[T](x: T) -> T {
    return x
}

def first_of[A, B](a: A, b: B) -> A {
    return a
}
```

调用处**显式**写类型实参，形状与下标调用不同点在于 `]` 后紧跟 `(`：

```vela
print(identity[int](7))          # 7
print(identity[str]("ok"))       # ok
print(first_of[str, int]("x", 5))
```

`f[int](x)` 的括号列表由 parser 识别为类型实参（`typeargs_ahead`：`[` 配对后
紧跟 `(`；合法的 `name[...](...)` 在旧语言里只有这一种读法——下标结果再调用原本
就被 resolver 拒绝）。类型实参本身走 `parse_type`，所以可以是：

- 基本类型：`int`、`float`、`bool`、`str`、`u8`、`i32`、`f32`；
- 用户 struct / enum：`Point`、`Score`；
- 数组类型：`Array[int, 4]`（长度必须是整数字面量）；
- 函数类型：`(int) -> int`；
- 另一个泛型实例：`Box[int]`、`Pair[str, int]`。

**本切片不做类型实参推断**：少写类型实参会被拒绝（见 3.2），没有
`identity(5)` 这种写法。这样每个实例在源码里都是显式、可缓存、可读的。

### 1.2 泛型结构体

```vela
struct Box[T] {
    value: T
    def get(self: Box[T]) -> T { return self.value }
    def set(mut self: Box[T], v: T) -> None { self.value = v }
}

struct Pair[A, B] {
    first: A
    second: B
}
```

- 类型位置：`mut b: Box[int] = Box[int](7)`。
- 构造调用也必须带类型实参：`Box[int](7)`；`Box(7)` 被拒绝。
- 字段类型、方法参数/返回类型、方法体内声明（`old: T = self.value`）里的 `T`
  都随实例替换；`self: Box[T]` 在 `Box[int]` 的克隆里变成 `Box$int`。
- 方法表、`mut self`、struct 构造、`Array[Box[int], N]` 的元素类型都沿用普通
  struct 的既有路径（克隆本身就是普通 struct 声明）。
- 嵌套类型实参：`Box[Box[int]]`、`Box[Box[Point]]` 都可用。

### 1.3 约束：trait 与 impl

```vela
trait Ordered {
    def lt(a: Self, b: Self) -> bool
}

trait Show {
    def show(a: Self) -> str
}

impl Ordered for int {
    def lt(a: int, b: int) -> bool { return a < b }
}

impl Show for int {
    def show(a: int) -> str { return to_str(a) }
}

def max_of[T: Ordered](a: T, b: T) -> T {
    if T.lt(a, b) { return b }
    return a
}

def describe[T: Ordered + Show](x: T) -> str {
    return T.show(x)
}
```

- `trait Name { def m(...) -> Ret ... }` 是一组**方法签名**；签名里的 `Self`
  表示实现类型。trait 不能有方法体（没有默认方法），trait 本身在本次切片里
  不带类型参数。
- `impl Trait for Type { def m(...) -> Ret { ... } ... }` 必须实现 trait 声明的
  全部方法，且不能多、不能少；参数个数、每个参数类型、返回类型都必须与把
  `Self` 替换为 `Type` 后一致（按规范化类型 key 比较，见 2.2）。
  `impl Ordered for Box[int] { ... }` 也支持：实现目标是具体实例 `Box$int`。
- 一个 (trait, 具体类型) 只能有一个 impl；重复 impl 报错。
- **多约束**：`[T: Ordered + Show]`（每个类型参数至多 8 个 bound）。
- 泛型结构体也能带约束：`struct Holder[T: Ordered] { ... }`；`Holder[Point]`
  只有在有 `impl Ordered for Point` 时才合法。
- 约束名必须是程序里声明过的 trait（即使模板从未被实例化也会检查名字）。
- **trait 是模块项**：与 `def`/`struct`/`enum` 一样，trait 声明在多文件程序里由
  模块加载器改名为模块限定的内部名 `Trait$<file>`（单文件根程序保持原名；有
  import 的根程序得到 `$0` 后缀），并在 loader 的声明表里登记 owner 文件与
  `pub` 导出位。跨模块使用必须导入：
  - `from geometry import Ordered`（可 `as` 别名）后，bound 和 impl 头可以写
    `Ordered`（加载器把引用改写到 `Ordered$<file>`）；
  - 或者 `import geometry as g` 后写 `impl g.Ordered for Point` /
    `[T: g.Ordered]`（限定 trait 引用由加载器解析到同一内部名）。
  私有 trait（声明前没有 `pub`）不能被其他模块导入或在 bound/impl 中限定使用：
  `from` 导入报 `cannot import private trait '...'`，限定使用报
  `cannot access private trait '...'`；未导入的模块 trait 按裸名不在 trait 表里
  （`unknown trait`）。两个模块各自声明同名 trait 互不冲突（内部名 `Pick$1` /
  `Pick$2`，见第 6 节的 `generics_trait_namespace`）。`impl` 目标类型按模块
  重命名后的名字（`Point$2`）做 key，不会冲突。

### 1.4 在泛型体中调用约束操作：`T.method(...)`

本切片里，多态代码要求一项操作要写成**以类型参数为接收者的静态形式**：

```vela
def max_of[T: Ordered](a: T, b: T) -> T {
    if T.lt(a, b) {          # T 是类型参数；lt 必须由 T 的某个 bound trait 声明
        return b
    }
    return a
}
```

- `T` 必须是当前泛型声明（函数或 struct 的方法所属的 struct）的类型参数；
- `lt` 必须是 `T` 的某个约束 trait 声明的方法；否则报错；
- 实例化时：concrete type key = `int` → 找 `impl Ordered for int` 里 `lt`
  对应的函数 → 把 `T.lt(...)` 改成对那个函数的普通调用（实参原样传入；trait
  方法把 `Self` 类型作为普通参数写出来，没有隐式 receiver）。
- 对普通具体值的方法调用（`b.get()`、`p.first_of()`）仍是原有的 struct
  method 机制，不受影响。
- 不支持 `a.lt(b)` 这种“具体接收者上的 trait 方法”写法（见第 7 节缺口）。

`T.lt(...)` 的绑定发生在**模板克隆**时，所以泛型体内出现未在约束中声明的方法
会在实例化该模板时报错（诊断带模板体内调用的行号）。从未实例化的模板不做
调用改写（只校验 trait 名存在）。

## 2. 实现

代码在 `compiler/src/generics.vel`（新文件，~1900 行；由
`tools/link-compiler.vel` 拼进 `build/compiler.vel`）。driver 在模块装载完成之后、
resolver/checker 之前调用一次 `gen_expand(nd, ty, mem, diag, cx)`；模式
`run`、`debug`、`check`、`emit-llvm`、`build` 共用同一条路径，所以解释器与
LLVM 看到的是**同一棵单态化后的树**。

### 2.1 管线

```
lex → parse (模板语法、trait/impl、类型实参)
    → loader (模块重命名、import 绑定；trait 改名 Trait$file、trait 引用改写与可见性检查)
    → gen_expand:
        1. 收集模板 / trait / impl；把它们从顶层链摘除
        2. 校验所有模板的类型参数约束名（trait 必须存在）
        3. 处理 impl：校验方法签名/完整性/重复，生成顶层函数 Trait$Key$method
        4. 就地重写具体程序：类型应用 → 实例命名类型；带类型实参的调用 → 实例函数
        5. 实例化被触发时：深克隆模板（带类型替换），把新声明追加到顶层链尾
           （依赖先于使用者：字段/参数类型的实例先完成）
    → resolve（两阶段 struct 注册，见 2.4）
    → check → interpreter / LLVM backend
```

快路径：程序里没有任何泛型声明/trait/impl、没有任何 `[T]` 形态的类型应用或
显式类型实参时，`gen_expand` 扫描后直接返回——编译器自举源码（不使用泛型）
就是这条路径，所以普通程序的成本接近零。即使没有模板，显式类型实参实例
（如 `add[int](1, 2)`，`add` 不是泛型）也会进入完整路径得到明确诊断。

### 2.2 类型表与命名

`ty` 的类型记录由 4 个 int 扩成 8 个（`state.vel` 的 `ty_base/ty_elem/ty_len`
等 helper 与 parser 的 `ty_add`）：

| word | 含义 |
|---|---|
| 0 | kind：1 = 普通命名/数组/函数签名；2 = 泛型应用；0 = 应用的实参记录 |
| 1 | 名字 handle（应用：泛型声明名；函数签名：`fn`；数组：`Array`）|
| 2 | 元素类型（数组）或返回类型（函数），否则 -1 |
| 3 | 数组长度或函数参数个数，否则 -1 |
| 4 | 泛型应用的实参个数（其余为 0）|
| 5–7 | 保留（-1）|

泛型应用 `Box[int]` 与函数签名同构：应用记录之后紧跟 `nargs` 个记录，
每个记录的 word 1 存一个实参类型下标；`ty_garg(ty, t, j)` 读取它们。
类型池容量从 262144 words 扩到 1048576 words（131072 条记录），对应全部
`Array[int, N]` 形参的机械替换（合并 main 后也包括其新增函数）。

**命名**（同时是实例缓存 key 与 impl 查找 key）：`gen_ty_key` 生成规范文本：

```
int                    基本类型 / 用户 named 类型 / 模块重命名后的 Point$2
Box$int                Box[int]
Box$Box$int            Box[Box[int]]
Pair$int$str           Pair[int, str]
Array$int$4            Array[int, 4]
Fn$int$int$int         (int) -> int 的函数类型（实参里出现时）
```

实例的 mangled 顶层名 = 模板名 + `$` + 实参 key：`max_of$int`、
`Box$int`、`Box$int$str`。`$` 在 LLVM 标识符中是合法字符；用户标识符不能含
`$`，模块加载器只会在末尾加 `$<file>` 数字，不会与这些 key 撞车。名字对
读者可读（诊断里显示 `Box$int` 这样的类型名）。

**替换与实例化**：`gen_subst_type` 递归处理：

- 类型参数名 → 对应的具体类型下标；
- `Array[T, N]` → `Array[subst(T), N]`（N 原样）；
- 函数类型 `(T) -> T` → 新签名记录及参数记录；
- 泛型应用 `Inner[T]` → 先递归替换实参并 `gen_inst_struct(Inner, args)`，
  得到实例名 `Inner$int`，返回一个普通 named 类型记录。
- 具体的 `Box`/`Box[...]` 应用在 clone 阶段一律转成普通 named 记录，所以
  **resolver 及之后只看得到普通标称类型**。

**实例化与递归**：`gen_inst_struct` / `gen_inst_function` 用 `key` 查
`MEM_GINST` 备忘录：不存在 → 标记为“进行中”(-1) → 克隆 → 写回 clone 节点。
进行中的 key 再次被同一模板引用（`Box[T]` 的方法签名、相互引用的 `Pair[A,B]`
与 `Pair[B,A]`）会直接得到 key 而不递归。克隆完成按完成顺序 `gen_append_top`
追加到顶层链尾。新实例还通过 `decl_record` 登记到模块的声明表（owner =
模板声明所在文件），这样“不能在结构体所属模块之外构造含私有字段的 struct”
这一隐私检查对 `Box$int` 仍然成立：模板字段的 `pub` 位随克隆保留；克隆
属于模板的模块。

### 2.3 trait / impl 表

都在 `state.vel` 预留的 arena 区域（`MEM_GEN/IMP/IMPL/TRT/GINST/GIMPL`）：

- `MEM_TRT`：trait 的模块限定内部名（`Trait$<file>`；单文件根程序是原名）、
  首个签名节点、方法数。
- `MEM_IMPL`：(trait, type key, 方法数)，用于“是否存在 impl”和重复检查。
- `MEM_IMP`：(trait, type key, method, 生成的顶层函数名)，用于 `T.op` 的静态分派。
- `MEM_GEN`：泛型模板：声明节点、kind（1 函数 / 2 struct）、名字、tparam 链头。
- `MEM_GINST`：实例备忘录。

`impl` 处理后，每个方法变成顶层 `def`，其名字通过
`decl_record` 之外的方式不暴露给用户：`Trait$TypeKey$method`（如
`Ordered$int$lt`、`Ordered$Box$int$lt`）。函数表/方法表不记录 impl 关系，
后续阶段只需要普通函数。

**trait 的命名空间与可见性**由模块加载器负责（`driver.vel`）：

- `trait` 是顶层声明，与 `def`/`struct`/`enum` 走同一条改名规则：多文件程序里
  改成 `Trait$<file>`；`note_decl` 把 (内部名, owner 文件, kind, `pub` 位) 记进
  loader 的声明表，`decl_owner` / `decl_pub` 的同一套查询同时服务 trait。
- 解析 trait 引用（bound 节点 word 1、impl 节点 word 1）有三个来源：本模块
  声明（`rename_trait_refs` 跟着声明改名）、`from M import Trait [as T]`
  （from-import 绑定后同样由 `rename_trait_refs` 改写，`decl_kind_name` 对
  trait 报 "trait"）、以及 `import M as m` 的限定写法 `m.Trait`
  （`resolve_qualified_traits` 对 bound 和 impl 头解析别名，检查 `decl_pub`）。
- 私有 trait：`from` 导入报 `cannot import private trait '...'`；限定使用报
  `cannot access private trait '...'`；没有导入时裸名不在 trait 表里，按
  `unknown trait` 报错。同一 trait 名在不同模块互不冲突。
- `from M import a.b`（点号模块路径）由 `at_from_import_shape` 识别；这既服务
  `from std.collections import Ordered`，也让上面的 trait 导入在标准库上可用。

### 2.4 resolver 的两阶段 struct 注册

原实现一趟里既登记 struct 名又立刻解析字段类型，所以字段只能引用**已经出现
过**的 struct。泛型实例在类型替换时可能互相/向前引用（`Box[Point]` 的克隆
追加在链尾，却在 `Point` 之前被解析；嵌套实例依赖 `Inner$int` 先于
`Box$int`）——因此 `resolver.vel` 拆成：

1. `add_struct_name`：对每个 top-level struct 建行、压 `SYM_STRUCT` 作用域；
2. `add_struct_body`：字段/方法填充（此时所有 struct/enum 名字都在表里）。

`add_struct_body` 开始处把 `STB_FOFF` / `STB_MOFF` 重置为当前
sfl/met 游标（`add_struct_name` 时它们还没有分配字段，只是占位）。
副作用是同一文件里 struct 字段类型不再依赖声明顺序；这也算修正了旧语义的
一个隐式限制（见 `resolver.vel` 注释）。enum 的 layout 行仍在 pass 1 登记。

### 2.5 模板克隆与 AST

模板节点保留原节点池里的 AST，只从顶层链摘除（`gen_collect`），不参与
resolve/check。实例是对模板 AST 的**深克隆**（`gen_clone_expr/stmt/body`）：
每个克隆节点是新节点（新 `NT_*`、新 slot，由 resolver/checker 正常填充），
字面量/字符串引用沿用原偏移（buffer 是全局的）。

- 函数/方法：参数、返回类型、局部绑定类型、字段类型都经过 `gen_subst_type`。
- 支持克隆的表达式：字面量、名字、call、binop、unary、boolop、cmp、index、
  attr、list、slice、await，以及 **lambda（kind 48）**：参数/返回类型与 lambda
  的签名类型记录都做 T 替换（`gen_subst_type` 重建 fn 记录），低 6 位 flags
  保留（bit 1 = 表达式体）；块体 lambda 的 return 清理链同样修正。
- 语句：decl/assign、augassign、expr、return、if/elif/else、while、for、
  break/continue/pass、match、unpack、defer/errdefer 标记。模板里的 match 使用
  main 的 arm 布局（word 1 pattern 树、word 2 guard、word 4 body）：克隆递归
  复制 pattern 树（`gen_clone_pattern`：47 wildcard / 49 pattern / 50
  or-pattern，子模式与 or 分支的 nx 链逐节点复制）、guard 表达式和 body，
  binding 链留给 resolver 重新计算；具体程序上的 `gen_mono_*` 也遍历 lambda
  body 与 guard，lambda 内部的 `Box[int]` 这类应用随之改写。
- `return` 的 defer/errdefer 清理链：见 2.6。
- 未支持的构造（例如嵌套 def）给出明确的 `type error: ... not supported
  inside a generic body yet`，不会静默生成错代码。
- 泛型**方法**（在方法自己头上再带 `[U]`）不支持：报“generic methods are not
  supported … put the type parameter on the struct”。方法可以自由使用所属
  struct 的类型参数。
- 泛型 **enum**、`extern c` 泛型函数、`async def` 泛型函数显式拒绝。

### 2.6 defer / errdefer 的克隆修正

parser 把 `defer` 的语句链既挂在 `return` 的 word 8/9 上，也追加到函数体
末尾；`errdefer` 的语句链只挂在末尾 marker（kind 43）的 block 上。
resolver 只沿函数体链（以及 marker 的 block）走语句，所以克隆时：

- `gen_clone_stmt` 对 return 先不克隆链，把原链头暂存在 word 2/3（return 的
  这两个 word 原本不用）；
- 整个 body 克隆完成后，`gen_fix_returns_*` 在原顶层体链中定位原链头的位置，
  把克隆 return 的 word 8/9 指向**克隆体里的同一位置**（normal defer）或
  克隆 marker 的 block 头（errdefer）；
- 这样 resolver 恰好走一遍清理语句，解释器/LLVM 在 return 时读到的也是已
  绑定、已解析的克隆节点。

### 2.7 约束满足检查

`gen_check_bounds` 在每次实例化（struct 或函数）时按模板的 tparam 链依次：

- 找 trait（模板级验证已经确保存在）；
- `key = intern(gen_ty_key(concrete_type))`；
- 要求 `MEM_IMPL` 中存在 `(trait, key)`；否则
  `type error: type 'Point' does not implement trait 'Ordered', required by type
  parameter 'T'`，行号是触发实例化的调用/类型使用处。

`impl` 校验（`gen_check_impl_method`）：参数个数相等；逐参数比较
`gen_ty_key_self(trait_param_type, self_key)` 与 `gen_ty_key(impl_param_type)`；
返回类型同理；trait 的每个方法都必须有实现；impl 不得有多余方法；同一
(trait,key) 不得重复；impl 方法体必须存在。

### 2.8 不等长的行号与诊断

模板体里的报错用模板节点的原始行号（源文件里的行）；实例化点的的约束失败
用触发处的行号。多个源文件时 `path_for_line`/`line_for_file` 按合并后的行号
映射回原文件（与旧诊断一致）。

### 2.9 自举、IR 体积与 VSHIM_BUF_MAX

- 编译器源码本身不使用泛型语法（bootstrap seed 必须能编译它）；`generics.vel`
  只用已有语言特性。合并 main 后编译器源码也不使用 lambda/pattern 新语法。
- **`VSHIM_BUF_MAX` 的评估（最终：保持 main 的 64 MiB，不抬高）**：
  `runtime/vela_llvm_shim.h` 在本分支最终与 main 完全一致（64 MiB）。测量记录：
  - main 691819c 的编译器（patterns + lambdas）自举 IR 是 **58,183,641 字节**，
    低于 64 MiB = 67,108,864 字节，所以 main 自身不需要提高上限。
  - 未合 O2 的中间轮次：只加 generics 后 76,710,233；+573d6d3 后 77,321,839；
    +224bf47（team/types）及泛型侧对它们的克隆/替换支持后 **80,261,194 字节**
    （`tools/build.ps1` fixpoint），超过 64 MiB **13,152,330 字节**。当时中间
    提交确实因此把上限提到 128 MiB（128 MiB 的 59.8% 被使用，余约 54.0 MB），
    不是静默扩容，数值记录在案。增长来自 generics.vel（~2100 行单态化/trait/
    克隆实现）被编进编译器、trait 命名空间/可见性 pass，以及泛型 clone 对 main
    lambda/pattern/Option/Result AST 的支持；都在编译器自身源码里，都会进 IR。
  - 合并 main 4b02f09（team/perf 给 LLVM 模块加 `default<O2>`）后，同一
    `build/compiler.vel` 的 fixpoint IR 是 **38,134,125 字节**（O2 把编译器
    自身 IR 从 80.26 MB 降到 38.13 MB）；再合并 main 5fa1d06（sugar kinds
    52–54 + ownership 遍历补丁）后是 **39,507,764 字节**；再合并 f3466f7
    （team/iterators：for-in kind 56、typed iterator protocol）后是
    **40,349,924 字节**，约为 64 MiB 的 60.1%。因此 128 MiB 不再必要：本分支
    把 `VSHIM_BUF_MAX` 恢复为 main 的 64 MiB，并用 64 MiB 重新构建验证
    （`RESULT: ok`，fixpoint 40,349,924 字节相同）。上限仍是拒绝线，
    `VSHIM_ERR_TOO_LONG` 依然在 64 MiB 处拒绝。
- `compiler/bootstrap/vela.c` 用 `build/old-emitter.exe emit-c build/compiler.vel`
  重新生成（1,932,946 字节 C）；`tools/build.ps1` 重新走 C seed → stage2 →
  IR 不动点：**40,349,924 字节逐字节相同**，耗时约 237 秒，RESULT: ok。
  （历史记录：该 C seed 与 old-emitter 路径已在 task-17 2026-12-26 切片中删除，
  现在引导用 LLVM 构建的原生种子 `compiler/bootstrap/vela-seed.exe.gz`，见
  RUNTIME_SELFHOST.zh-CN.md。）

### 2.10 与 main（patterns/lambdas/types/perf/ownership/selfhost/sugar）合并

- 合并基线：main **5fa1d06**。递进链：691819c（team/patterns、team/lambda、
  runtime intern）→ 573d6d3（selfhost 输出下沉；全量 326/326）→ 224bf47
  （team/types：Option/Result、`expr?`；+12 = 338/338）→ 4b02f09（team/perf
  的 `default<O2>`、team/ownership 的 move/borrow 检查、team/selfhost 的
  stdout/stderr/float 输出下沉；main 日志 374/374）→ 7bf1d0f（team/sugar：
  链式比较与条件表达式，AST kinds 52–54）→ aaa2f1a（sugar/runtime 合并；
  main 日志 382/382）→ **5fa1d06**（ownership 遍历补丁：遍历 kind 51/52/53/54
  的操作数，新增 3 个 own_* refuse 测试）→ **f3466f7**（team/iterators：for-in
  kind 56、typed iterator protocol、iter stdlib 与测试）。
- main 的 AST 新节点：46 unpack、47 wildcard、48 lambda、49 pattern、50
  or-pattern、51 try、52 ifexpr、53 cmpchain、54 cmplink、56 forin；
  **f3466f7 的 iterator 用 kind 56 表示 for-in**，因此泛型节点最终改为
  **57 tparam / 58 bound / 59 targ / 60 trait / 61 impl**（`state.vel` 的
  `NK_*` 常量；`generics.vel`、parser、loader、dump、docs 全部引用常量）。
  泛型 flags 仍是 64（generic 声明）和 128
  （trait 方法签名）；main 在 kind 48 lambda 的 word 6 高位移位存签名类型，
  这两个 flag 只出现在 def/struct/enum 节点上，不冲突。
- main 的 patterns（嵌套 pattern、or-pattern、guard、exhaustiveness）与 lambda
  （闭包、thunk、`VSHIM_MAX_PARAMS=20`、24 字节函数值）代码全部保留；合并后
  `-Filter lambda` 8/8、`-Filter pattern` 14/14 通过（4b02f09 之后）。
- 573d6d3 的 selfhost 输出下沉（`llvm_backend.vel` 把 `emit_int`/`print` 的
  整数、分隔符、换行等下沉到共享 helper；`runtime/vela_llvm_runtime.c` 删除
  `vela_llvm_emit_int` 等 wrapper）也一并合并：该 delta 新增的 48 处
  `Array[int, 262144]` 改成 `Array[int, 1048576]`；`llvm_backend.vel` 从
  main 573d6d3 版本 + 尺寸替换得到（与旧 HEAD 的语义差异恰为 main 的 159 行
  delta）。构建走 old-emitter C seed → stage1 → stage2（历史；该 C seed 已被
  task-17 的原生 LLVM 构建种子取代），不依赖旧的 runtime 包装符号。
- 类型表保持本分支的 8-word 记录：main 新增的函数签名/类型 helper 全部改为
  `Array[int, 1048576]` 并走 `ty_*` helper（`driver.rename_ty` 等也处理 app/
  arg/fn 记录）。
- 泛型 clone/mono 适配 main：lambda（kind 48）的签名/参数/返回类型做 T 替换、
  保留低 6 位 flags、克隆 body；match arm 用 main 布局（pattern 树/guard/
  body），`gen_clone_pattern` 深克隆 47/49/50 树、guard 表达式，binding 链留给
  resolver；`gen_mono_*` 遍历 lambda body/guard。新测试
  `generics_patterns_lambda` 覆盖。
- 224bf47 的 team/types：`Option[T]`/`Result[T,E]`（resolver 的
  `prelude_materialize` 把应用具体化成合成 enum）、`expr?`（新 AST kind 51）
  以及 checker/interpreter/llvm_backend 的对应分支全部保留。泛型侧适配：
  - `prelude_materialize` 的类型池扫描改成 8-word 布局，跳过 kind 2 的应用
    记录块（`t = t + 1 + ty[t * 8 + 4]`）而不是遇到第一个非 kind-1 就停；
  - `gen_subst_type` 对 `Result[T,E]` 同时替换 elem 和 len 两个类型槽
    （len 不是数组长度）；`gen_ty_key`/`gen_ty_key_self` 给 Option/Result 生成
    `Option$...`/`Result$...$...` 的唯一 key；
  - `expr?`（kind 51）在 `gen_clone_expr`/`gen_mono_expr` 按操作数克隆/遍历；
  - 新测试 `generics_option_result`（泛型函数返回/匹配 Option[T]、
    `swap_res[T](Result[T,T])`、泛型体内的 `o?`），解释器与 LLVM 一致。
- 4b02f09 的 team/perf + team/ownership + team/selfhost 全部保留：自动合并进
  checker/resolver/interpreter/llvm_backend 的 O2 pass、move/borrow 检查、输出
  下沉没有与 8-word 类型表冲突（本轮只新出现 6 处 `Array[int, 262144]` 签名，
  全部改成 1048576；没有新增的 `ty[... * 4]` 直接下标）。
  `runtime/vela_llvm_shim.h` 最终取 main 的 64 MiB 版本（见 2.9），
  `VSHIM_MAX_PARAMS=20` 保持不变。
- `dump.vel` 补齐泛型节点：kind 57 tparam、58 bound、59 targ、60 trait、61 impl
  都有专用分支；泛型 def/struct/enum 头会打印 `tparam name=... bounds=...`
  链，带显式类型实参的 call 会打印 `targs` 段（`targ type=...` 复用
  `d_type`，支持嵌套应用）。`vela parse` 在 `generics/functions.vel`、
  `constrained.vel`、`trait_visibility.vel` 上都不再出现 `unknown-node-*`；
  非泛型文件的 dump 输出不变（digest 照旧）。§7 的 dump 缺口关闭。
- 5fa1d06 的 sugar（AST：52 ifexpr `a=then b=cond c=else`；53 cmpchain
  `a=首操作数 b=首个 kind-54 link c=link 数`；54 cmplink `a=op b=rhs`，nx
  链）：main 的 parser/checker/interpreter/llvm_backend/dump 分支全部保留；
  泛型侧在 `gen_clone_expr` 深克隆 52/53（逐 link 克隆 54 链）并在
  `gen_mono_expr` 遍历它们的操作数/条件/分支；新测试 `generics_sugar` 覆盖
  泛型体内的链式比较、条件表达式和作为 if 条件的链式比较（in/out、2/b、
  5/200、1/0，解释器与 LLVM 一致）。main 的 `sugar_syntax` dump digest 照旧
通过（新增的 57–61 dump 分支只在泛型节点出现时输出）。
- 5fa1d06 的 ownership 遍历补丁（kind 51 try、52 ifexpr、53 cmpchain、54
  cmplink 的操作数 moved-use 检查；3 个 own_* refuse 测试）原样保留并随全量
  测试通过。
- f3466f7 的 team/iterators：for-in 新语句 kind 56（`a=变量名 b=iterable 表达式
  c=body 首语句 d=语句数`）、typed iterator protocol（`next()`/`iter()`/Step
  enum）、iter stdlib、文档与测试全部保留。与泛型的两处交点：
  - **kind 冲突与重编号**：main 的 iterator 占用了 kind 56（for-in）；本分支的
    泛型节点从 56–60 移到 **57 tparam / 58 bound / 59 targ / 60 trait / 61 impl**
    （`state.vel` 的 NK_*、dump 的五个 arm 与三个 tparam 头检查、注释与文档
    同步；for-in 的 kind 56 保持 main 的语义）。旧的 `if k == 56` tparam dump
    arm 与 main 的 forin arm 不再重叠。
  - 泛型体里的 for-in：`gen_clone_stmt` 克隆 kind 56 的变量名、可迭代表达式和
    循环体；`gen_mono_stmt` 遍历 iterable/body；`gen_fix_returns_stmt` 沿 body
    修 return 清理链。新测试 `generics_iterators`（泛型体内数组/str 的 for-in、
    range-for）覆盖；解释器与 LLVM 一致。
- 标准库、文档、golden、seed、digest 按合并后的树重锁。

## 3. 诊断

所有诊断都是 `vela: type error: ...` 加 `  at <file>:<line>`；`refuse`
测试逐字钉住它们。主要几类：

### 3.1 约束不被满足

```vela
struct Point { x: int }
...
p: Point = max_of[Point](a, b)
```

```
vela: type error: type 'Point' does not implement trait 'Ordered', required by type parameter 'T'
  at tests/cases/generics/check_cases/unsatisfied_bound.vel:20
```

### 3.2 泛型调用与类型应用的形状错误

| 写法 | 诊断 |
|---|---|
| `identity(5)`（无类型实参）| `generic 'identity' needs explicit type arguments: write identity[...](...)` |
| `first[int](1, 2)`（`first[A,B]` 少一个实参）| `generic function 'first' takes 2 type argument(s), not 1` |
| `add[int](1, 2)`（非泛型函数带类型实参）| `'add' is not a generic function or type, so it does not take type arguments` |
| `b: Box = Box(3)`（泛型类型不带实参）| `generic type 'Box' needs type arguments: write Box[...]` |

### 3.3 trait 约束与实现错误

| 场景 | 诊断 |
|---|---|
| `[T: Missing]`（未知 trait）| `unknown trait 'Missing' in the constraint list of type parameter 'T'` |
| `T.eq(...)` 但约束 trait 没有 `eq`/T 无约束 | `type parameter 'T' has no trait bound declaring method 'eq': add the trait to the type parameter list` |
| impl 缺少 trait 方法 | `impl Ordered for int is missing method 'le'`（impl 行）|
| impl 多出方法 | `trait 'Ordered' has no method 'gt'`（方法行）|
| impl 返回类型不符 | `method 'lt' of 'impl Ordered for int' returns int, but trait 'Ordered' declares bool` |
| impl 参数个数不符 | `method 'lt' of 'impl Ordered for int' takes 1 parameter(s), but trait 'Ordered' declares 2` |
| 同一 trait/type 重复 impl | `duplicate impl of trait 'Ordered' for type 'int'` |

## 4. 例子

最小端到端（`tests/cases/generics/functions.vel` 的压缩版）：

```vela
trait Ordered {
    def lt(a: Self, b: Self) -> bool
}
impl Ordered for int {
    def lt(a: int, b: int) -> bool { return a < b }
}
def max_of[T: Ordered](a: T, b: T) -> T {
    if T.lt(a, b) { return b }
    return a
}
def main() -> None {
    print(max_of[int](3, 9))      # 9
    print(max_of[str]("pear", "apple"))   # 需要 impl Ordered for str
}
```

泛型容器：

```vela
struct Box[T] {
    value: T
    def get(self: Box[T]) -> T { return self.value }
    def set(mut self: Box[T], v: T) -> None { self.value = v }
}

def make[T](v: T) -> Box[T] { return Box[T](v) }

def main() -> None {
    mut b: Box[int] = make[int](7)
    b.set(11)
    print(b.get())          # 11
    bb: Box[Box[int]] = Box[Box[int]](b)
    print(bb.value.get())   # 11
}
```

## 5. 标准库泛型模块 `std.collections`

新文件 `library/std/src/collections/mod.vel`：

- `trait Ordered { def lt(a: Self, b: Self) -> bool }` + `impl Ordered for int`；
- `Box[T]`：`get`、`set`、`replace`（返回旧值）；
- `Pair[A, B]`：`swapped() -> Pair[B, A]`（一个方法体同时实例化两个互相
  引用的实例，验证递归/备忘录）；
- `max_of[T: Ordered]`、`min_of[T: Ordered]`；
- `identity[T]`。

用法：

```vela
import std.collections as coll
from std.collections import Ordered

struct Score { n: int }
impl Ordered for Score {
    def lt(a: Score, b: Score) -> bool { return a.n < b.n }
}

def main() -> None {
    mut b: coll.Box[int] = coll.Box[int](1)
    print(b.replace(5))            # 1（旧值）
    print(coll.max_of[int](3, 9))  # 9
    p: coll.Pair[int, str] = coll.Pair[int, str](1, "one")
    q: coll.Pair[str, int] = p.swapped()
    print(q.first)                 # one
    s1: Score = Score(4)
    s2: Score = Score(9)
    s3: Score = coll.max_of[Score](s1, s2)
    print(s3.n)                    # 9
}
```

这个模块没有依赖、不导入别的模块。`Ordered` 是 `std.collections` 的公开 trait：
`import std.collections as coll` 只用于限定访问 `coll.Box` / `coll.max_of`；
要在 root 里写 `impl Ordered for Score` 或约束 `[T: Ordered]`，需要
`from std.collections import Ordered`（加载器把引用改写到 `Ordered$<file>`），
或直接限定写 `impl coll.Ordered for Score` / `[T: coll.Ordered]`。`str` 没有
语言级 `<`，所以没有给 `str` 写一个“假装字典序”的 `Ordered` 实现——测试里
需要字符串实例时用 `len(a) < len(b)` 显式定义自己的 `impl`。

## 6. 测试与验证

`tests/manifest.txt` 末尾的 `# --- generics ---` 段，共 26 个检查：

- 11 个 `run`（LLVM 原生 + 解释器双跑，输出必须一致）：
  - `generics_functions` — 约束函数、嵌套泛型调用、多类型参数、函数类型参数、
    `defer` 在泛型体中的克隆；
  - `generics_structs` — `Box[T]`/`Pair[A, B]`、`mut self` setter、工厂函数、
    `Box[Box[int]]`、`Box[Point]`、`Array[Box[int], 2]`；
  - `generics_constrained` — 带约束的 `Holder[T: Ordered]`、多约束
    `[T: Ordered + Show]`、`impl Ordered for Box[int]`、`Point` 等；
  - `generics_collections_std` — 标准库 `std.collections` 与用户类型 `Score`
    的 `impl Ordered`；
  - `generics_module_use` — 跨模块：`import genlib as g` 与
    `from genlib import Wrapper, best, Ranked`，模块内 trait/impl/泛型结构体/
    受约束函数。
  - `generics_trait_namespace` — 两个模块都声明 `Pick`（一个选大、一个选小）、
    都 `impl Pick for int`；root 用 `a.winner[int]` / `b.winner[int]` 以及
    `from trait_same_name_a import Pick as PickA`、
    `from trait_same_name_b import Pick as PickB` 的约束分别实例化，证明两个
    trait 是不同模块项（内部名 `Pick$1`/`Pick$2`），互不冲突。
  - `generics_trait_visibility` — 公开 trait `Choice`：from-import 的约束与
    `impl Choice for Pair2`、别名限定的约束 `[T: tp.Choice]` 与
    `impl tp.Choice for Weight`、导入的泛型 struct `Boxed[int]`，以及私有 trait
    `Secret` 经其模块的公开包装 `sec.reveal_int` 仍可用。
  - `generics_patterns_lambda` — 泛型体内的 main 新特性：嵌套 pattern、
    or-pattern、guard、wildcard 的 `match`（按 `T` 多次实例化，pattern 树和
    guard 都每实例克隆）；返回捕获 `T` 值的 lambda、带 `T` 注解的表达式体/
    块体 lambda、把具体 lambda 传给泛型函数 `apply_twice[int]`。解释器与
    LLVM 原生输出一致。
  - `generics_option_result` — 泛型与 team/types 的 `Option[T]`/`Result[T,E]`
    组合：泛型函数返回并匹配 `Option[T]`、`swap_res[T](Result[T,T])` 同时替换
    两个类型槽、泛型体内的 `o?`（kind 51）；解释器与 LLVM 一致。
  - `generics_sugar` — 泛型体内的 sugar：链式比较（kind 53 + kind-54 link 链）、
    条件表达式（kind 52）以及作为 if 条件的链式比较；验证生成克隆对 link 链的
    深复制与实例化后的条件求值；解释器与 LLVM 一致（in/out、2/b、5/200、1/0）。
  - `generics_iterators` — 泛型体内的 for-in（kind 56）与旧 range-for（kind 12）：
    数组/str 的可迭代表达式、循环体与 return 清理链都随实例克隆；解释器与 LLVM
    一致（7、3、4、10）。
- 15 个 `refuse`（`check` 必须拒绝且诊断逐字匹配 golden）：
  `unsatisfied_bound`、`unknown_trait`、`trait_method_not_in_bound`、
  `trait_method_unconstrained`、`impl_missing_method`、`impl_extra_method`、
  `impl_wrong_return`、`impl_wrong_arity`、`missing_call_targs`、
  `wrong_targ_count`、`not_generic_call`、`generic_type_no_args`、
  `duplicate_impl`、`private_trait_import`（`from trait_secret import Secret`
  被拒绝）、`private_trait_use`（`[T: sec.Secret]` 的限定使用被拒绝）。

命令与结果（本次提交时）：

```
tools\build.ps1 -Quiet                      # C seed → stage2 → IR fixpoint
tests\run.ps1 -Filter generics -Quiet       # 26 passed, 0 failed
tests\run.ps1 -Quiet                        # 419 passed, 0 failed (of 419 checks, 790 captures)
tests\run.ps1 -Filter lambda -Quiet         # 8 passed, 0 failed（main 特性保留）
tests\run.ps1 -Filter pattern -Quiet        # 14 passed, 0 failed（main 特性保留）
```

`tests/golden/digests.txt` 已用 update-digests 机制重新锁定（合并 main 后
compiler 源文件变化较大；这是对源文件的正常重锁，不是放松）。完整构建的
IR 不动点结果见第 2.9 节；全量运行中 `selfhost_fixpoint` 也通过（generation 2
逐字节复现 IR）。main aaa2f1a（含 sugar/runtime 合并）的日志是 382/382；
5fa1d06 的 ownership 补丁新增 3 个 own_* 测试（应为 385）；f3466f7 的 iterator
合并再加 8 个测试（按 manifest；main 未重跑全量，应为 393）。本分支实测全量
419/419（790 captures）：393 个 main 测试 + 26 个 generics 检查全部通过。

## 7. 明确的缺口（不在本次切片内）

以下按诚实口径列出，没有一项被本文或测试声称为已完成：

1. **类型实参推断**：没有；所有调用/类型位置必须显式写 `[T, ...]`。
2. **泛型 enum**：parser 接受 `enum E[T]` 形状并报
   `generic enum 'E' is not supported in this slice`；只有泛型 struct/函数。
3. **泛型方法**（方法自己再带 `[U]`）：拒绝。方法使用所属 struct 的参数。
4. **trait 对象 / 动态分派 / `dyn`**、trait 之间的继承（supertrait）、
   **关联类型**、**默认方法体**、**泛型 impl**、**特化（specialization）**：
   都没有。约束只用于静态实例化与 `T.op(...)` 分派。
5. **具体接收者上的 trait 方法语法**：泛型体里必须写 `T.lt(a, b)`，不能写
   `a.lt(b)`；`impl` 里的方法不是 struct 的 method table 成员。
6. **`Self` 在 impl 体中**：trait 签名里的 `Self` 会被替换用于校验；impl 的
   方法签名要写具体类型（`int`、`Box[int]`），不能在其体内写 `Self`。
7. **const 泛型**：`Array[T, N]` 的 `N` 仍是整数字面量；没有 `[T, N]` 这样
   的长度参数。
8. **泛型函数作为一等函数值**：没有实例化后的函数指针/闭包值；只支持直接
   `f[int](...)` 调用。`(T) -> T` 这样的函数**类型**参数本身是支持的
   （`apply[T](f: (T) -> T, x: T)`）。
9. **impl 目标**：支持命名类型、泛型实例、模块重命名类型；数组/函数类型
    作为 impl 目标的路径没有测试覆盖（`gen_ty_key` 能拼出 key，但不作为
    已承诺特性）。
10. **约束检查的时机**：模板未实例化时只校验约束名存在；缺失 impl 只在
    实例化该模板时报告。trait 签名与 impl 的签名校验对所有 impl 都会做。
11. **性能**：每个不同的类型实参列表产生一份克隆（单态化膨胀）；没有
    跨编译单元/持久缓存。本次没有做优化。
12. **资源上限**：类型池 131072 条记录（1048576 words）；模板 4096、impl
    方法 4096、实例 4096、trait 1024（`state.vel`）。编译器 node/token 池
    未因本次变化而突破（自举源码不使用泛型；`gen_expand` 快路径返回）。
13. **`parse` dump 的可读性**：已关闭。`dump.vel` 为 kind 57–61 加了专用分支，
    泛型声明头打印 tparam 列表，显式类型实参的 call 打印 `targs`（见 2.10）。
    `vela parse` 对 `generics/functions.vel`、`constrained.vel`、
    `trait_visibility.vel` 不再输出 `unknown-node-*`。没有为泛型语法新增
    digest 锁，但既有文件的 dump 输出逐字不变（digest 通过）。

trait 的模块可见性原列在此处，已在合并 main 时实现并测试（见 1.3、2.3、
第 6 节），不再是缺口。main 的 lambda（kind 48）、模式 arm 新布局（kind 47/
49/50）、`unpack`（kind 46）、`expr?`（kind 51）在泛型体内也由克隆/单态化
支持（第 2.5、2.10 节）。

## 8. 文件清单

- `compiler/src/generics.vel`（新）：`gen_expand` 及全部模板收集、trait/impl
  处理、类型替换、AST 克隆、实例化、就地单态化、defer 修正、诊断。
- `compiler/src/state.vel`：8-word 类型记录 helper、`MEM_GEN/...` 区域、
`NK_TPARAM/BOUND/TARG/TRAIT/IMPL` 常量（值 57–61，避开 main 的 46–54 与 56 for-in）。
- `compiler/src/parser.vel`：类型应用、`[T: A + B]` 类型参数、trait/impl
  （上下文关键字）、`f[T](...)` 调用、trait 方法签名、`parse_trait_ref`
  （简单/限定 trait 名）、`impl_head_ahead`（`impl alias.Trait for T` 的形状
  判定）、点号模块路径的 `from a.b import x`；`fstr`/async 合成的 call 节点补
  `+4 = -1`（无类型实参的约定）。
- `compiler/src/resolver.vel`：struct 两阶段注册（先名字后字段/方法）。
- `compiler/src/driver.vel`：`rename_ty`/限定类型循环适配 8-word 记录与
  应用记录；trait 命名空间/可见性（`rename_trait_refs`、
  `resolve_qualified_traits`、trait 的 `note_decl`/`decl_kind_name`、from-import
  的 trait 改写）；五个执行/检查模式在 resolve 前调用 `gen_expand`。
- `compiler/src/dump.vel`：类型转储适配 8-word 记录并打印应用；kind 57–61 的
  专用分支、泛型声明头的 tparam 列表、显式类型实参 call 的 `targs`。
- `compiler/src/lexer.vel`：没有关键字变化（`trait`/`impl` 是上下文形式，
  仍是普通名字）。
- `runtime/vela_llvm_shim.h`：最终与 main 完全一致（`VSHIM_BUF_MAX` 保持
  64 MiB；中间轮次的 128 MiB 测量记录见 2.9）。
- `library/std/src/collections/mod.vel`（新）：`Ordered`、`Box[T]`、`Pair[A,B]`、
  `max_of`、`min_of`、`identity`。
- `tools/link-compiler.vel`：加入 `generics.vel` 为第 3 个 part（part_count 11）。
- `compiler/bootstrap/vela.c`：用 old-emitter 重新生成的自举快照（历史；task-17
  2026-12-26 切片已删除它，改为 `compiler/bootstrap/vela-seed.exe.gz`）。
- `tests/cases/generics/*.vel`（含模块 helper）、`tests/cases/generics/check_cases/*.vel`、
  `tests/golden/generics_*.out/.err`、`tests/manifest.txt`、`tests/golden/digests.txt`。
- `docs/GENERICS.zh-CN.md`（本文）、`docs/TYPE_SYSTEM_AUDIT.zh-CN.md`、
  `docs/ARCHITECTURE.zh-CN.md` 的状态更新。

## 9. 与审计条目的对照

[TYPE_SYSTEM_AUDIT.zh-CN.md](TYPE_SYSTEM_AUDIT.zh-CN.md) "泛型与约束"要求：

- "泛型必须是真正的类型参数，不是把名字改写成几个固定槽" — ✅ 模板 AST
  按具体类型实参克隆，不限制可实例化类型。
- "函数/struct/enum 都能带参数" — 函数和 struct ✅；enum 部分完成（拒绝，
  见第 7 节）。
- "约束用独立接口/能力集合描述" — `trait` 声明 + `impl` 证据；`T.op` 静态
  分派 ✅。
- "后端不能把任意类型擦成机器整数；需要单态化或等价的静态实例化" — ✅
  单态化在 resolve 前完成，解释器/LLVM 都运行具体克隆。
- "泛型集合与字符串的 API 必须基于泛型，不得维护一份份固定容量玩具类型"
  — 新增 `std.collections` 的 `Box[T]`/`Pair[A,B]`；它是值容器，不是 growable
  的 `Vec`（Vela 的 struct 不能有数组字段，且没有堆分配的通用元素存储），
  growable 集合仍是后续工作，本文不声称完成。

其余审计条款（闭包、迭代器、Result/`?`、所有权/借用等）由 main 上其它分支的
合入继续推进；合并后本分支保留并回归验证了 main 的 lambda（3/3）与
patterns（12/12），没有把它们算作本分支的新能力。
