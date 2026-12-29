# Vela 内存与指针模型（typed raw pointers 切片）

本文描述**当前提交已经实现**的切片，以及完整内存模型的目标边界。它不是完整模型：
尚未实现的借用的引用（`&T`/`&mut T`）、智能指针、对象引用、GC 或带运行时 provenance
的指针都在第 7 节逐条列出。本次有意先交付一个可编译、可测试、能自举的纵向切片，
而不是把 `std.mem` 的整数地址换个名字。

**当前状态（main `2d84e00`，2026-12-29）**：本文的 typed raw pointers 切片仍是
当前实现边界；完整内存/指针模型由 **task-25** 承担（暂停未完成，排在 llvm-sys
typed ABI 之后）：无安全 `&T`/`&mut T`、生命周期/NLL、`Drop`/部分移动、真
non-null 引用；typed raw pointers 仅标量 pointee、无 provenance，越界/悬垂/双重
释放仍是 UB 且未检测；安全 `std.mem` 仍暴露裸 `int` 地址；数组/`str`/`bytes`
切片视图缺失（只有 `str` 的 `s[a:b]`/`s[a:]`）。C 运行时已在 P0 完全自举收口
删除：`std.mem` 的 typed 分配包装经安全 `std.sys`（`sys/windows.vel` 的
`vela_ptr_alloc_*`/`vela_ptr_null_*` 声明）调用 LLVM 生成的 `vl$ptr_*` helper，
不再有 `runtime/vela_llvm_runtime.c`；`std.mem` 模块自身 0 extern、无 unsafe。
task-25 完成前不得声称比 Rust 安全或生产成熟。

## 1. 为什么不是 `int` 包装

`std.mem` 现有的 `block/load_i64/store_i64` 把地址当 `int`：任何整数都能进入
`load_i64`，`p + 1` 是整数加法而不是按元素步长，函数签名也看不出“这是 `int` 的
指针”。本切片新增语言级的**类型化原始指针类型**：

```vela
*mut int        # 可写，指向 int
*const int      # 只读，指向 int
*mut u8         # 字节缓冲
*const u8
*mut i32 / *const i32
*mut float / *const float
```

指针是独立类型，不能与 `int` 互相赋值，算术/比较运算符对指针在**检查器**直接拒绝；
释放或转成整数必须显式写 `ptr_to_int`，而 deref/write/offset 必须写在 `unsafe def`
里。这样安全函数可以持有、传递、返回指针（它们只是不透明句柄），却无法读、写或
移动指针指向的内存。

参考对象与取舍：

- **Rust** References / Raw Pointers：`*const T`/`*mut T` 的拼写、`unsafe` 边界、
  “deref 是 unsafe 契约、指针算术按元素步长、在同一分配内才合法”的规则。切片没有
  照搬 Rust 的 lifetime 语法（未实现）。
- **C / C++ ABI**：指针是一个机器字；`extern c` 的参数/返回值可以是 `*const T`/
  `*mut T`，与 C 的 `const T*`/`T*` 在同一寄存器/栈槽上传递；未定义行为（越界、
  空指针解引用、释放后使用）不作为 Vela 的安全保证，而是 `unsafe` 调用者的合同。
- **Python 的 ctypes / memoryview**：借鉴“原始地址 + 显式长度 + 元素类型”分开
  表达的思路（本切片用单独长度参数，不把长度塞进指针）；Vela 不采用 Python 的
  动态类型/对象引用，因为语言已有所有权与静态类型。
- 句柄/对齐/空指针的规则按 C ABI 与 Rust `align_of`/`is_null` 的常识，不引入未
  验证的新语义。

## 2. 类型表示（编译器的实现事实）

- 类型表仍为 8-word 记录。指针类型是 `kind=1`、`base=intern("*const"|"*mut")`，
  **word 5 存 pointee 的 type 索引**；word 2 保持 -1，所以现有数组代码不会把指针
  误认成 `Array`。
- 打包 kind：`K_PTR`（23；main 的 `K_GROUP` 占 22）在低 8 位；bits 8..39 为
  `pointee_packed * 2 + mut`。
  `pack_kind/unpack_len` 原样复用；`ptr_elem_pk(packed)` 取回 pointee 的 packed
  kind，`ptr_is_mut(packed)` 取 mut 位。指针类型相等比较整个 payload
  （`ck_same_type` 对 `K_PTR` 比较 `unpack_len`），所以 `*mut int` 与 `*const int`
  或 `*mut u8` 都不是同一个类型。
- 运行值：指针是机器字标量。解释器 cell 与 LLVM slot 都按标量装载/复制；
  LLVM 的 `ll_type_of(K_PTR)` 是 `ptr`，`ll_esize(K_PTR)` 为 8。
- 本切片的 pointee 只允许标量：`int`（8 字节）、`float`（8）、`i32`（4）、
  `u8`（1）。`ptr_load/store/offset/size_of/align_of` 会对其他 pointee（struct、
  array、str、嵌套指针）给出具名拒绝；指针类型本身可出现在参数/返回值/
  `unsafe extern c def` 声明中。`bool`/`f32` pointee 暂未列入（见第 7 节）。

## 3. `unsafe def` 与安全边界

顶层函数可以写：

```vela
unsafe def touch(p: *mut int) -> None {
    ptr_store(p, 7)
}
```

本切片沿用 main 的 task-13 FFI 安全边界（不是另造的一套）：`unsafe def`、
`unsafe extern c def` 和 `unsafe { ... }` 三种形状由 `parse_unsafe_stmt` 解析；
`unsafe def`/`unsafe extern c def` 节点带 flag `256`（`FLAG_UNSAFE`）。检查器用
`VM.unsd` 深度表示当前 unsafe 上下文（`unsafe def` 体从 0 置 1，`unsafe { ... }`
块递增/恢复，因此可嵌套）；main 的 `ck_unsafe_call` 在调用点拒绝安全上下文中
调用 `unsafe def` 或 `unsafe extern c` 声明，也拒绝把 unsafe 函数/外部函数当值。
以下**编译器原语**同样只在 `vm.unsd > 0`（`unsafe def` 体或 `unsafe { ... }`
块内）允许，否则是类型错误：

> `ptr_load`、`ptr_store`、`ptr_offset`、`ptr_eq`、`ptr_is_null`、`ptr_to_int`、
> `ptr_size_of`、`ptr_align_of`、`ptr_addr_of`、`ptr_addr_of_mut`

（`ptr_size_of`/`ptr_align_of` 是静态可算的常量，但保留在 unsafe 集合里，语义上
它们描述的是原始指针的布局契约。）

安全代码仍可：
- 声明/传递/返回指针类型变量与参数；
- 调用 `std.mem` 的分配/空指针包装（`alloc_*`/`null_*`，内部用 `unsafe { ... }`
  块只取得一个地址，不解引用），例如 `mem.alloc_int(4)`、`mem.null_int()`。

调用 `unsafe def` 或 `unsafe extern c def` 必须位于 unsafe 上下文（由 main 的
`ck_unsafe_call` 强制）；方法不能声明为 `unsafe def`（parser 拒绝）；lambda 需要
自己的 `unsafe { ... }` 块，不继承外层块上下文。

`ptr_store` 的整数宽度规则沿用绑定规则：`int` 值可以存入 `*mut i32`/`*mut u8`，
按低位截断，**不**做运行期范围检查（本切片没有窄化检查）；浮点只接受同宽
`float`。`ptr_addr_of_mut` 不检查变量是否声明为 `mut`——它是 unsafe 原语，
把可变性责任交给调用者。两者都在第 7 节列为缺口。

## 4. 原语语义

| 原语 | 类型规则 | 语义 / 契约 |
|---|---|---|
| `ptr_load(p)` | `p: *const T` 或 `*mut T`，返回 `T` | 读一个 `T`；`u8` 零扩展、`i32` 符号扩展到 `int` 值 |
| `ptr_store(p, v)` | `p: *mut T`，`v: T`；返回 None | 写一个 `T`；`*const T` 被拒绝（`needs a *mut T pointer`） |
| `ptr_offset(p, n)` | `p: *const T`/`*mut T`，`n: int`；返回同 mut 的指针 | 按**元素**偏移 `n`（步长 `sizeof(T)`），不是字节偏移；等价 LLVM GEP |
| `ptr_eq(a, b)` | 两个相同的指针类型；返回 bool | 地址相等（同一对象/同一偏移）；不同类型拒绝 |
| `ptr_is_null(p)` | 任意指针；返回 bool | 与空指针比较 |
| `ptr_to_int(p)` | 任意指针；返回 int | 地址的数值形式；只用于日志/`mem.release` 等 |
| `ptr_size_of(p)` | 标量 pointee；返回 int | `sizeof(T)`（8/8/4/1） |
| `ptr_align_of(p)` | 标量 pointee；返回 int | 本切片 `alignof(T) == sizeof(T)`（malloc 返回的块至少 16 对齐） |
| `ptr_addr_of(x)` | `x` 是标量变量名；返回 `*const T` | 该变量槽的地址（`*const`） |
| `ptr_addr_of_mut(x)` | 同上；返回 `*mut T` | 可写槽地址 |

`ptr_offset` 的边界、`ptr_load/store` 的空指针/越界/悬垂、`ptr_addr_of` 返回地址
在变量离开作用域后的使用、释放后使用、重复释放都是 **unsafe 合同**：native 程序
可能崩溃或读到垃圾，这不是类型系统的承诺；测试只运行合同内程序。对照测试见
`tests/cases/core/ptr_basic.vel` 与 `check_cases/ptr_*_refuse.vel`。

指针算术不通过 `+`/`-`/`==` 运算符表达：`*mut int + 1`、`p == q`、`*p` 这些写法
在检查器会被拒绝（错误信息指向 `ptr_offset`/`ptr_eq`/`ptr_load`），避免“安全
语法里偷偷做指针运算”。

## 5. 分配、空指针与 FFI typed ABI

`library/std/src/mem/mod.vel` 提供（普通 `pub def`，内部调用安全 `std.sys`，不
解引用）：`alloc_int/alloc_u8/alloc_i32/alloc_float` 返回 `*mut T`，
`null_int/null_u8/null_i32/null_float` 返回 `*const T`。当前链路由 `std.sys`
（`ptr_alloc_*`/`ptr_null_*`）转交 `sys/windows.vel` 的
`unsafe extern c def vela_ptr_alloc_*`/`vela_ptr_null_*`（签名就是 `*mut T`/
`*const T`），LLVM 后端再把这些符号降为每模块生成的 `vl$ptr_*` helper（UCRT
`malloc` 入口）——**C 运行时已在 P0 删除，`runtime/vela_llvm_runtime.c` 不存在**；
`std.mem` 业务模块 0 extern、无 unsafe。Vela 侧 `unsafe extern c` 的参数/返回类型
仍是 `*mut T`/`*const T`，LLVM 生成真正的 `ptr` 类型签名，C 侧收到/返回同样的
机器指针，这就是 **FFI typed pointer ABI** 的实现与测试面（`ptr_basic` 中的
`unsafe extern c def vela_ptr_sum_i64(p: *mut int, n: int)`，在 `unsafe def main`
内调用）。

分配失败/`n <= 0` 返回空指针；释放用 `mem.release(ptr_to_int(p))`（`ptr_to_int`
是 unsafe 原语）。`ptr_alloc` 不初始化内存，`ptr_load` 未写入的块是未定义值——
测试只读取自己写过的位置。

## 6. 执行路径

- **LLVM（native）**：`ptr_load/store/offset` 直接构建 LLVM `load/store` 和
  `getelementptr`；`ptr_eq/ptr_is_null` 是 `icmp eq`；`ptr_to_int` 是 `ptrtoint`；
  `ptr_addr_of` 取变量槽的 alloca 地址；`ptr_offset` 的步长来自 packed pointee
  kind 的 LLVM 类型。结果经 `default<O2>`，没有运行时包装开销（零成本目标）。
- **解释器**：本切片明确 **native-only**：`do_builtin` 对这些 id 统一 trap
  “raw-pointer operations are native-only in this slice...”，因为解释器的数组/堆
  是自身池，没有可暴露的宿主地址空间（与现有 `addr` 的解释器拒绝同一理由）。
  这不是用后端差异规避语义：所有安全/类型/unsafe 规则都在共享检查器中；需要运行
  指针程序的路径由语言规范明确限定为 native。
- 测试模式：`ptr_basic` 是 manifest 的 `native` 用例；refuse 用例在共享检查器
  `check` 即失败。

## 7. 明确的缺口（不能声称完整模型）

1. **安全借用引用 `&T`/`&mut T` 尚未实现**：没有借用语法、生命周期标注/推断、
   NLL、独占别名（aliasing）分析、禁止悬垂引用的类型规则；现有所有权仍是
   参数按值/数组 Move/单次调用的借用掩码（`docs/OWNERSHIP.zh-CN.md`），不能
   替代借用检查器。
2. **没有带运行时 provenance/边界的指针**：没有分配表、边界检查、tagged pointer、
   指针 provenance 传播或 Miri 式动态别名/UB 检测；越界/悬垂/双重释放是 UB 合同。
3. **pointee 只支持标量**：不支持 `*mut struct`、`*mut Array[T,N]`、`*mut str`、
   `*const *const T`（类型可写但原语会具名拒绝）；没有 `bool`/`f32` pointee。
4. **unsafe 边界已与 main task-13 合并**：`unsafe def`/`unsafe extern c def`/
   `unsafe { ... }` 和调用点门槛都是 main 的语义；指针原语只额外要求 `vm.unsd>0`。
   仍没有：不继承外层上下文的 unsafe lambda 语法（lambda 需要自己的 unsafe 块）、
   `unsafe def` 方法（parser 拒绝）、模块级 capability 声明；unsafe 内错原型/越界
   仍是作者责任。
5. **缺少的 API**：typed `realloc`、`memcpy`/`memmove`/`slice`/`bytes view`/typed
   `free`（用 `ptr_to_int`+`mem.release` 代替）、`ptr_cast`/类型间转换、
   `null_mut`、`ptr_is_aligned`、对数组/切片视图的 typed pointer；数组/`str`/
   `bytes` 切片视图整体缺失（只有 `str` 的 `s[a:b]`/`s[a:]`，见 §7.8 与
   FEATURE_GAP_MATRIX）。
6. **generic 交互**：`*const T` 不能出现在泛型类型参数替换/单态化中（`gen_ty_key`/
   `gen_subst_type` 未处理指针记录；compile-time 可能报未知键/误配）；没有 trait
   的 unsafe 方法（main 的 parser 拒绝所有 `unsafe def` 方法）。
7. **`addr_of` 只接受变量名**（局部/参数槽），不接受字段、数组元素或临时值；
   `ptr_addr_of` 的借用生命周期检查不存在。
8. **std.mem 旧整数 API 仍在**：`block/load_i64/...` 保留给旧代码，没有迁移到
   typed API；新代码应使用 `alloc_*`/原语。安全 `std.mem` 仍暴露裸 `int` 地址
   （task-25 需把底层 API 收进安全边界）；数组/`str`/`bytes` 切片视图缺失，
   只有 `str` 的 `s[a:b]`/`s[a:]`。
9. **窄化/别名细节**：`ptr_store` 对 `int -> i32/u8` 低位截断，不做范围检查；
   `ptr_addr_of_mut` 不检查变量是否 `mut`；没有运行期别名检查。

## 8. 测试

- `tests/cases/core/ptr_basic.vel`（`native`）：分配、空指针、`ptr_load/store`、
   逐元素 offset、`ptr_eq`、size/align、`ptr_to_int`、u8/i32 窄化宽化、float、
   `ptr_addr_of`/`ptr_addr_of_mut`、零大小分配返回 null、以及 typed FFI
   指针参数（`vela_ptr_sum_i64`）。
- `tests/cases/core/check_cases/ptr_safe_refuse.vel`：安全函数中调用 `ptr_load`。
- `.../ptr_mut_refuse.vel`：通过 `*const int` 写。
- `.../ptr_value_refuse.vel`：`ptr_store` 值类型与 pointee 不匹配。
- `.../ptr_arith_refuse.vel`：`p + 1` 被拒绝。
- `.../ptr_compare_refuse.vel`：`p == q` 被拒绝，要求 `ptr_eq`。

实现位置（当前树）：`compiler/pkgs/syntax/src/parse_grammar.vel`、
`compiler/pkgs/sema/src/{resolver,checker,generics}.vel`、
`compiler/pkgs/core/src/state.vel`、`compiler/pkgs/interp/src/interpreter.vel`、
`compiler/pkgs/llvm_backend/src/*.vel`、`library/std/src/mem/mod.vel`、
`library/std/src/sys/{mod,windows}.vel`、`tests/manifest.txt`；无 C runtime 文件。

**任务指向**：上述缺口与完整内存/指针模型由 **task-25** 承担（暂停未完成，排在
llvm-sys typed ABI 之后）；`std.sync`/`std.thread` 的伪安全句柄由 task-38 重做；
`base64` O(n²)/concat malloc 不释放等内存行为由 task-39 审计；宏/注解/元编程/
条件编译/`import *`/re-export/`pub(crate)`/模块接口/泛型 trait 完整形态/切片等
语言设计基线由 task-40 产出。task-25 完成前不得声称比 Rust 安全或生产成熟。

## 9. 合并 main a8005f8 与自举/容量记录

- **unsafe 语义以 main task-13 为准**：`unsafe def`、`unsafe extern c def`、
  `unsafe { ... }`、`FLAG_UNSAFE=256`、`VM.unsd` 深度、`ck_unsafe_call` 的调用点
  门槛与函数值拒绝全部来自 main；本分支只删掉合并前的临时 `vm.ckunsafe` 草案，
  把指针原语的 gate 接到 `vm.unsd`，并把自己的 `std.mem` 包装改成
  `unsafe extern c def` + 安全 `pub def` 内的 `unsafe { ... }` 调用。
- **编号避让**：main 的 task-18 占用 `K_GROUP=22` 与 B id 52–56（
  `B_CANCEL..B_GROUP_WAIT`），所以 `K_PTR=23`，`B_PTR_*` 改为 57–66。
- **AST 容量（与 team/pkg 4e903ff 对齐）**：合并后的链接源码超过 main 种子的
  131072 节点上限（seed 在 `build/compiler.vel` 第 33376 行报 `too many syntax
  nodes`）。最终采用 team/pkg 同一套 **139264 nodes 双 bank 布局**：
  `NODE_FIRST()=131072`、`NODE_MAX()=139264`、`MEM_NT2()=1432000`，只有
  `nt_get/nt_put` 分 bank；所有节点数组 `Array[int, 1392640]`，LLVM 每节点缓存
  `Array[int, 140288]`，`LL_NODES()=NODE_MAX()`，parser 的 `new_node` 上限为
  `NODE_MAX()`。第一 bank 仍是 [1,600,000, 2,648,576)，第二 bank 是
  [1,432,000, 1,497,536)；本分支没有 package context，其上方的小表结束于
  1,358,192，所以 1,432,000 起仍是空闲区，不需要移动其它表（`mem` 大小不变）；
  类型注记池的 131072 条上限不变。合并源码实测约 133.3k 节点，在 139264 内。
- **自举**：合并源码超出 main 种子时，先用临时 worktree 里的 main a8005f8 +
  容量上调（过渡期 196608 单 bank）构建过渡种子；用过渡种子构建本树得到
  fixpoint 45,723,477 字节；随后切换到上面的 team/pkg 139264 双 bank 布局，
  再用该种子重建（seed → stage2）——**LLVM IR fixpoint 45,755,594 字节一致**，
  `-RegenerateSeed` 生成最终种子 **2,357,629 字节**。
- **最终验证**：`tests/run.ps1 -UpdateDigests -Quiet`：**450 passed, 0 failed
  （450 checks, 846 captures）**，含 `selfhost_fixpoint`；指针 6 项（7 captures）
  与 main 的 unsafe 10 项（15 captures）均通过；`tools/check-repository.ps1` ok。

## 10. AST/token 容量上调记录（2026-12-26，team/shrt；与 team/shos、team/refs 共享布局）

- 基线 main `1a9e590` 的链接编译器实测 **138,685 / 139,264 节点**、
  **262,002 / 262,144 token**（余量 579 / 142）。本轮 runtime 生成 helper
  首次构建即报 `too many syntax nodes`，因此三支自托管分支统一到同一 parked
  布局，避免合并时出现不同容量常量：
  - `NODE_MAX()=147456`，`nd: Array[int, 1474560]`（全部函数签名/分配同步），
    LLVM 字面量/结构类型缓存 `Array[int, 148480]`（`NODE_MAX()+1024`）。
  - 第二节点 bank 仍在 `MEM_NT2()=1432000`，16384 条记录到 **1,563,071** 结束；
    `MEM_LIBROOT()=1580000`（原 1,560,000），位于第二 bank 之后、`PKG_OPT`
    （1,595,000）之前。其它表/池与 `MEM_SIZE()=3741696` 未动。
  - token 池 **393,216**：`tk: Array[int, 2359296]`（393216*6），
    `tkf`/`flt: Array[float, 393216]`（每 token 一格），lexer `push_tok` 上限
    393,216。
- 引导：原 main 种子（139,264/262,144）先构建**仅含容量布局变更**的源并
  `-RegenerateSeed`，得到过渡种子（`vela.llvm_backend.vel` 仍为 main 版本；
  IR fixpoint **46,881,287 字节一致**，种子 **2,412,238 字节**）。随后新容量
  种子构建 arena 切片（runtime 临时保持 main 旧导出以链接旧种子生成的代码，
  IR mismatch 预期，产出修复后的 stage2），最终以 stage2 为 interim seed 跑
  `tools/build.ps1 -RegenerateSeed` 得到入库种子。
