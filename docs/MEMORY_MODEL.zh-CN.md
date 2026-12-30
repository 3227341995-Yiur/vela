# Vela 内存与指针模型（typed raw pointers）

> **状态更新（2026-12-29，team/ptr-model `c543a96`，已随 main 合并）**：typed raw
> pointers 已从早期标量切片扩展为完整切片：全部 pointee（bool/f32/str/struct/enum/
> array/嵌套指针/函数值）、struct 字段与数组元素 `addr_of`、realloc/typed free/
> memcpy/memmove/alignment/cast 等 20 个原语、泛型指针支持。**当前实现事实、原语
> 语义、测试与剩余缺口以 §11 为准；§1–§9 保留为早期切片的历史记录。**

本文描述 typed raw pointers 切片及完整内存模型的目标边界。它不是完整内存模型：
安全借用 `&T`/`&mut T` 已有保守的两阶段切片（§12，词法借用区间、返回引用单输入
生命周期省略、`&*r`/`&mut *r` 重借用、`*r += v`、通过引用调方法；仍无 NLL、显式
生命周期、引用字段/闭包捕获，详见 `docs/OWNERSHIP.zh-CN.md` 第 4 节）；`Drop`/部分移动、运行时
provenance/边界检查、volatile/atomics、`Send`/`Sync`、数组/str/bytes 切片视图仍由
后续 task-25/task-39/task-40 承担（§11、§12 列明）。`std.mem` 裸 `int` 地址 API
已在 safety-api 合并（`7ea5821`）中收紧为 `unsafe def`，不再是安全代码逃逸口；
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

## 11. typed raw pointer 完整化（task-25 第一阶段，team/ptr-model，`c543a96`）

> 本节取代 §1–§9 中“仅标量 pointee / 缺 API / 泛型不支持”等早期描述；这些功能已在
> 2026-12-29 落地（联合树包含 stdlib 内存切片）。

**已实现**
- **pointee 类型**：`*const T`/`*mut T` 支持 `bool`、`f32`、`str`、struct（含嵌套字段/
  指针字段）、enum、`Array[T,N]`（含 struct 数组）、嵌套指针 `*mut *mut int`、函数值
  pointee（存 Vela closure 记录指针，不是 C 函数指针 ABI）。`ptr_load`/`ptr_store`
  对聚合值按值复制/内联拷贝。
- **类型表示**：`K_PTR` payload 改为 pointee 描述符 id*2+mut；描述符表 `MEM_PTRD()`
  （1,440,000，16384 条）保存完整 pointee packed kind（避免 30-bit inline payload
  截断）。诊断用 `ck_type_name` 递归输出完整 `*mut T` 类型名。
- **addr_of（place 规则）**：支持局部/参数变量、嵌套 struct 字段、数组元素（含嵌套
  字段/元素）；`ptr_addr_of_mut` 要求根绑定 `mut`（含 `mut` 参数），非 mut、字段非
  mut、临时值均拒绝；`ptr_addr_of` 只读可用且写入拒绝。
- **原语（20 个，全部 unsafe-only）**：`ptr_load/store/offset/eq/is_null/size_of/
  align_of/to_int/addr_of/addr_of_mut` 之外，新增/补全 `ptr_cast`（*mut→*const 允许、
  *const→*mut 拒绝、需上下文类型）、`ptr_from_int`（仅 unsafe）、`ptr_is_aligned`、
  `ptr_null`、`ptr_realloc`（保留内容；0 计数释放并返回 null；负数/溢出 panic；
  失败 null 旧块有效）、`ptr_free`（typed）、`alloc_value`、`alloc_array`、
  `ptr_memcpy`、`ptr_memmove`（按元素计数；重叠正确）；`ptr_size_of`/`ptr_align_of`/
  `ptr_offset` 使用 LLVM 数据布局（struct 填充、数组 stride 精确）；`ptr_store` 对
  int→i32/u8 做运行期范围检查；`ptr_eq` 允许同 pointee 的 mut/const 比较。
- **泛型**：`gen_ty_key`/`gen_ty_key_self`/`gen_subst_type` 处理指针 pointee；
  `idp[*mut int]`、`read_via[int]`、`Holder[*mut int]` 等通过。
- **安全/unsafe 边界**：20 个原语均经 `is_ptr_builtin` 要求 `vm.unsd>0`；安全函数取
  地址/解引用/alloc/cast/free 均拒绝；`ptr_cast`/`ptr_from_int` 只在 unsafe 可用，
  无安全 int→ptr 工厂；`*mut T → *const T` 赋值/实参/返回允许、反向拒绝。
- **解释器边界**：解释器以 `is_ptr_builtin` 对全部 20 个原语统一 native-only trap；
  共享检查器类型/unsafe 规则一致；新 `ptr_interp_boundary` 用例记录。
- **模块**：新增 `compiler/pkgs/sema/src/check_ptr.vel`（330 行）与
  `compiler/pkgs/llvm_backend/src/lower_ptr.vel`（430 行）；`checker.vel` 经
  `ck_ptr_call` 委托，`lower_expr.vel` 经 `is_ptr_builtin` 分派。`llvm_shim` 新增
  `LLVMABIAlignmentOfType`/`LLVMOffsetOfElement` 绑定与 `vshim_type_align`/
  `vshim_type_field_offset`。
- **测试**：新增 positive（`ptr_struct`、`ptr_scalars`、`ptr_ops`、
  `ptr_narrow_overflow` panic、`ptr_interp_boundary` refuse-interp）与 12 个 refuse
  检查用例（const→mut、参数协变反向、addr_of_mut 非 mut、临时 addr_of、ptr_cast
  const→mut/无类型、ptr_from_int 安全调用、错 struct pointee store、free const、
  memcpy 类型不符、字段 addr_of_mut 非 mut、安全取地址）；更新 manifest/golden/digests。

**验证（联合树，含 stdlib 内存切片）**
- 正常完整构建 `tools\build.ps1 -Quiet`：`RESULT: ok`；LLVM IR fixpoint
  **52,008,016 字节一致**；self-compile、emit、package build 通过。
- seed：fixpoint 后以已验证 stage2 `build\vela.exe` 用 `tools\seed.ps1 pack` 重打
  （**2,592,803 字节**）；inflate 回 exe SHA-256 与 stage2 一致，再 pack 的 gzip
  SHA-256 与入库 seed 一致。
- 全量测试：**480 passed, 0 failed（480 checks，895 captures）**，含
  `selfhost_fixpoint` 与 stdlib 新 `memory_text_linear`。
- checkrepo：**RESULT: ok**，**1,096 tracked files**（联合树）。
- 注：seed 未因后期只改文档/注释而重打；fixpoint/测试反映 `c543a96` 编译器源码。

**仍开放的缺口（不能声称完整内存模型/内存安全）**
1. 安全借用 `&T`/`&mut T` 已由 §12 的保守切片实现（局部/参数 + 字段/数组元素
   place、词法块/语句借用区间、独占/共享冲突检查、单输入引用的返回引用与生命
   周期省略、重借用、复合赋值、方法调用、两引擎一致）；NLL/最后使用分析、显式
   生命周期标注、多输入引用消歧、引用字段/聚合存储/闭包捕获、方法返回引用、
   `&T`↔raw pointer 转换、切片借用、`Drop`/部分移动、未初始化规则仍未实现。
2. 无 provenance/运行期边界/有效性/对齐/别名检测；越界、悬垂、双重释放、UAF、
   未对齐、重叠 memcpy、`ptr_from_int` 伪造地址仍是 unsafe UB 合同；`ptr_offset`
   不做边界/乘法溢出检查；Miri-like 检测未做。
3. `str`/`bytes`/数组切片视图整体缺失（只有 `str` 的 `s[a:b]`/`s[a:]`，数组切片仍
   被拒；`Array[Array[T,N],M]` 也不是现有类型系统一部分）。
4. `volatile`/MMIO、atomics/内存序、`Send`/`Sync`、panic 跨 FFI、`ptr::swap`/
   `offset_from`/`read_unaligned`/`NonNull`/`transmute` 等未做；enum pointee 路径
   实现但未有专门测试；函数 pointee 不是 C 函数指针 ABI。
5. `std.mem` 旧裸 `int` 地址 API 仍是安全边界缺口（安全代码可用 `ptr_to_int(p)` +
   `mem.load_i64` 绕过 typed pointer 门禁）；std.sync/std.thread 假安全（task-38）、
   runtime `concat` malloc 不释放/arena 回收（task-39）、完整语言设计（task-40）仍未完成。

## 12. 安全引用 `&T` / `&mut T` 与借用检查（task-25，team/safe-refs / team/safe-refs2）

安全 Vela 现在有 `&T` / `&mut T` 类型、前缀借用 `&place` / `&mut place`、解引用
`*r`（读）、`*r = v`（写，仅 `&mut T`）以及 `(*r).field` / `(*r)[i]`；函数参数
可以是 `&T` / `&mut T`，调用点与函数体共用同一套共享检查器。完整规则、诊断与
保守限制见 `docs/OWNERSHIP.zh-CN.md` 第 4 节；这里只记录内存模型层面的状态与
实现落点。

**实现落点**
- 类型：`K_REF=25` packed kind，payload 与 typed pointer 共用 `MEM_PTRD` 描述符表
  （`(descriptor id * 2 + mut) * 256`），`ref_pk`/`ref_is_mut` 在
  `compiler/pkgs/core/src/state.vel`；`type_kind`/`type_packed`/`param_packed`/
  `expr_packed` 在 `core/src/type_info.vel`。
- 语法：`parse_base.vel` 的 `&T`/`&mut T` 类型臂（嵌套引用、`Array[&T,N]`、
  Option/Result/Future 引用实参、函数类型中的引用、泛型实参中的引用解析期拒绝）；
  `parse_grammar.vel` 的 `parse_unary` 前缀 `*`（kind 64）与 `&`/`&mut`
  （kind 63）。二元按位 `&` 与乘法 `*` 语法不变。
- 检查：`sema/src/check_own.vel` 的 `ck_own_*` 借用位图（每槽共享/可变两位，
  语句级临时借用 + 块级绑定借用）、`ck_own_alias` 的调用参数冲突、重借用规则、
  `ck_expect_ref`；`sema/src/check_ref.vel`（新模块）的 place 根、引用 origin 表
  （`ORIG_BASE`，哪个引用参数/本地 owner 派生）、返回引用 origin 检查、
  `ck_own_ref_promote`（借用提升的根/重借用槽）、`ck_own_life_arg`（调用结果
  生命周期实参 = 被调函数唯一引用形参的实参）、`ck_deref_write_ok`、
  `ck_own_write_reborrow_guard`；`checker.vel` 的引用赋值/写穿透/返回引用规则
  （单输入引用省略、0 或多引用参数拒绝、方法返回引用拒绝）/函数值拒绝/自动解
  引用方法接收者/`*r += v`；`resolver.vel` 的引用局部/参数与字段/载荷拒绝；
  `generics.vel` 的 `&T` 键/替换镜像指针。
- 解释器：`interp_values.vel` 的 `K_REF` 编码（`mem` cell 下标非负；标量数组池
  元素与 `K_AX` 元素负编码）、`set_ref`/`ref_read`/`ref_write`、
  `place_cell`/`dst_packed_of` 的 deref 支路；`interp_exec.vel` 的 `place_addr`
  与 `eval_expr` 63/64、`store_place` 的 `*r = v`；`place_addr` 对 `&*r` 复用
  源引用编码、对 `&(*r)[i]` 取源引用指向的数组；`call_method` 对引用接收者自动
  解引用（`r.m()` 与 `(*r).m()` 都操作 pointee 存储）。引用不是复制值：`*r = v`
  写回 owner 的 cell/池，owner 立即读到新值。
- LLVM：`ir_builder.vel`/`rt_io_os.vel`/`rt_helpers.vel`/`rt_async.vel` 把 `K_REF`
  映射为 `ptr`（参数、局部、alloca、A 数据布局按 8 字节）；`lower_expr.vel` 的
  `k==63`（复用 `ll_ptr_addr_of`）、`k==64`（`ll_ptr_load_value`）、
  `ll_field_addr`/`ll_index_addr` 的 deref 支路；`lower_stmt.vel` 的 `k==64`
  保留聚合结果槽、`*r = v` 用 `ll_ptr_store_pk`、`ll_aug` 的 deref 目标；
  `ll_ptr_addr_of` 的 `k==64` 支路取源引用指针值；方法调用对引用接收者按
  pointee 结构查找方法、`mut self` 经 `(*r)` 时直接传源引用指针。
- 测试：`tests/cases/core/ref_*.vel`（11 个 `run`：shared read、&mut 写回、
  字段、数组元素、跨函数传递、返回共享引用、返回可变引用、重借用/复合赋值/
  方法调用、返回重借用、返回字段引用、循环中的引用）与
  `tests/cases/core/check_cases/ref_*.vel`
  （42 个 `refuse`，覆盖共享/可变冲突、借用期间读写移动 owner、非 mut 取
  `&mut`、通过 `&T` 写、从引用移出、引用字段/数组、临时借用、`&mut` 移动后
  再用、`&T`/`&mut T` 不匹配、闭包捕获、引用存入 struct、整体数组赋值、
  返回引用的来源/歧义/无引用参数/方法返回、按值参数/局部返回、写/移动被返回
  引用借用的 owner、重借用冲突、共享引用调用 `mut self`、复合赋值共享引用、
  引用结果传给 int、元素借用后移动整个 owner、闭包在 owner 被借用时捕获、
  移动引用后重借用等）。

**支持范围（被接受程序的性质）**
- 引用只能由局部或参数 place（变量、struct 字段、数组元素及其嵌套）经
  `&place`/`&mut place` 取得；借用记在**根绑定**槽上。
- 共享借用可并存；可变借用独占；借用存活期间根绑定不能写/移动/再借用；
  `&T` 存活允许只读访问，`&mut` 存活读写移动全拒绝。
- 借用区间：作为实参等的 `&place` 是临时借用，到语句结束；初始化引用绑定的借用
  存活至声明它的块结束。不是 NLL。
- 引用绑定与引用参数：`r: &T = &place`、`r: &mut T = &mut place`；`&T` 是
  Copy、`&mut T` 非 Copy（作为值传递会移动绑定）；引用类型不变、无隐式转换；
  `&mut T` 只能初始化/接收 `&mut T`。
- 解引用：只允许引用绑定名；`*r` 读，`*r = v`、`(*r).f = v`、`(*r)[i] = v`
  仅 `&mut T`；`(*r).f`/`(*r)[i]` 读可用于 `&T` 与 `&mut T`。
- 返回引用：函数恰好一个引用参数时，可 `return r` / `return &*r` /
  `return &mut *r` / `return &(*r).f` / `return g(r)`（可追溯到该参数）；调用点
  把结果借用绑定到对应实参 owner：临时借用覆盖语句，绑定初始化提升到引用绑定
  的块；`&T`/`&mut T` 精确匹配。
- 重借用：`&*r`（共享）与 `&mut *r`（独占，要求 `r: &mut T`）把借用记在 `r`
  的槽上；共享重借允许读 `*r`、拒绝写/`mut self`/`&mut *r`，可变重借独占 `r`；
  作为实参的临时重借到语句结束即释放，可继续使用 `r`。
- 复合赋值 `*r += v` 等（数值 pointee）；`(*r).m()` 与自动解引用 `r.m()` 的
  方法调用（`mut self` 需要 `&mut` 接收者）。
- 两引擎一致：正的 `run` 用例同时解释执行与编译执行并比对输出。

**明确拒绝 / 未完成（不能声称完整借用检查或完整内存模型）**
1. 没有 NLL/最后使用分析、显式生命周期参数/标注（`'a`）、多输入引用的生命周期
   消歧（>1 个引用参数 + 返回引用在定义处拒绝）；借用检查是根绑定粒度
   （`&mut s.a` 与 `&s.b` 冲突，`&mut a[0]` 与 `&mut a[1]` 冲突）。
2. 方法不能返回引用；不把引用存入 struct/enum/数组/Option/Result/Future/全局；
   闭包不能捕获引用；不支持引用字段；不支持嵌套引用、`Array[&T,N]`、函数类型
   中的引用、泛型实参中的引用；带引用参数的函数不是一等值；lambda/async 不
   接受引用参数。
3. 不支持 `mut` 引用重新绑定、不支持对 `*r` 整体赋数组、不支持非数值 pointee 的
   复合赋值、不支持字段读取的自动解引用（`r.x`）、不支持对调用返回值直接解
   引用（`*f(&x)` 先绑定到引用绑定）。
4. `&T`/`&mut T` 与 `*const T`/`*mut T` 之间没有转换（`ptr_cast` 仍只处理指针），
   没有 `&T`/`&mut T` 的 FFI ABI；`Send`/`Sync`、跨线程/异步引用未做。
5. 没有 `Drop`/部分移动/未初始化分析；借用检查只保护安全引用本身，
   `unsafe` raw pointer 的 UB 合同不变（`std.mem` 裸 `int` 地址 API 已由
   safety-api 合并 `7ea5821` 收紧为 `unsafe def`）。

**验证（phase-2 当时：基线 main `c79dbc7` 的 `team/safe-refs2` 分支，2026-12-30）**：
正常完整构建 `tools\build.ps1 -Quiet`：`RESULT: ok`，LLVM IR fixpoint
**54,725,197 字节一致**；`-UpdateDigests` 重录 62 条 digest 后全量
`-TestOnly -Shards 6`：**570 passed / 0 failed（570 checks，1,010 captures，含
`selfhost_fixpoint`）**；checkrepo ok（1,281 tracked files）；seed 2,719,827 字节
（SHA-256 `3C5480613F6E1B68A979A3D127BA53E167DB9DCF2CF8C19B3E33A63E0F7951FC`），
解压 8,411,136 字节（SHA-256
`AEC0EF94B0C97215BC61498F88146003C72707254A482A9588F6237DA69373B6`）。

**当前 main `92714b4`（含 size 档，2026-12-30）**：正常完整构建 `RESULT: ok`，LLVM IR
fixpoint **54,736,467 字节一致**（两代默认 O2 IR）；全量 `-TestOnly -Shards 6`：
**570 passed / 0 failed（570 checks，1,010 captures）**；checkrepo ok（1,281 tracked）；
seed **1,767,303 字节**（SHA-256
`DE0CFCD8C6CCA5795E78EEC64481C617B48C74407267211E2D5F3FD21D217D4D`），解压
`build/vela.exe` **4,976,128 字节**（SHA-256
`D2DDA0D37EBD3BACDAA2E45DDFD20D692F87B934FE41CDEC17DB76A2627E57E5`）。
