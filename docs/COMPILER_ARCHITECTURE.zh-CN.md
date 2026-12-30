# Vela 编译器架构：从拼接源码到模块/包分层

本文回答三件事：**编译器源码以前为什么是一个拼接的单文件、问题有多大**；
**目标 workspace 的包/模块 DAG 与 FFI 分层是什么**；**如何分阶段迁移，以及本轮
实际交付了哪一步、用什么证据验收**。

当前基线：`main 6590f11`（2026-12-30）：在 I-06/I-07 第一切片 typed
`llvm_sys` 边界之后，又合入了 safety-api 第一切片（std 安全边界收紧、typed
`Channel`、Buffer move-only）、safe-refs 第一切片（`c79dbc7`：`&T`/`&mut T`、
保守词法借用检查）、safe-refs 第二切片（`de21926`：返回引用+单输入生命周期
省略、`&*r`/`&mut *r` 重借用、`*r += v`、通过引用调方法）、仅 Vela 的内容哈希
构建/测试缓存（`f777fa3`）、工具链 size 档（`01d8e3f`，`92714b4` 把生效的
`VELA_SIZE_OPT` 档计入缓存键）与脚本源码减半（`88165cd` 合并 `team/scripts-core`、
`6590f11` 合并 `team/scripts-pkg`）；task-25 仍 in_progress/未完成。验证为
**570/0（1,010 captures）、fixpoint 54,736,467、1,281 tracked files**，详见
文末“当前基线 6590f11”附录与
[ROADMAP.zh-CN.md](ROADMAP.zh-CN.md)。§1 的审计历史基线是 `63df312`（模块化
之前）；§2 的包清单/依赖图已按本切片更新为 **9 包**。关联文档：
[ARCHITECTURE.zh-CN.md](ARCHITECTURE.zh-CN.md)（当前树结构）·
[PACKAGES.zh-CN.md](PACKAGES.zh-CN.md)（包/工作区/锁）·
[SELFHOST_CLOSURE.zh-CN.md](SELFHOST_CLOSURE.zh-CN.md)（自举收口）·
[FFI_BOUNDARY.zh-CN.md](FFI_BOUNDARY.zh-CN.md)。

**结论先行**：编译器源码已不再是"按依赖顺序拼接的 13 个无 import 文件"。
原先的 `compiler/src` 模块树（file = module、默认私有 + 显式 `pub`、
`from ... import ...`，循环 import 在加载期被拒绝）已收敛为
`compiler/vela.pkg` workspace：**9 个包**（`compiler/pkgs/<pkg>/src/`），每包有
`vela.pkg`，依赖图无环，由 Vela 自己的包工具消费 `--pkg-context` 构建。
LLVM-C ABI 是独立包 **`llvm_sys`**（`llvm_sys/src/llvm_sys.vel`）：
**12 个 opaque 句柄类型**（`LLVMContext`、`LLVMModule`、`LLVMType`、`LLVMValue`、
`LLVMBasicBlock`、`LLVMBuilder`、`LLVMTarget`、`LLVMTargetMachine`、
`LLVMTargetData`、`LLVMAttribute`、`LLVMPassBuilderOptions`、`LLVMError`，均为
空 marker struct），**129 个私有 `unsafe extern c def`**（不是旧文档写的 130/
123：按 LLVM 23.1.1 头文件逐项核对；llvm-abi 时为 125，size 档为 `iroutliner`
新增 `LLVMGetFirstFunction`/`LLVMGetNextFunction`/`LLVMCountBasicBlocks`/
`LLVMGetValueName2` 后为 129 个 LLVM-C 入口；指针/句柄全部是
`*mut T`/`*const T`，`const char*` 为 `*const u8`、`char*` 为 `*mut u8`、
`T**` 为 `*mut *mut T`，`size_t`/`uint64_t` 为 `int`（x64），`unsigned`/C 枚举/
`LLVMBool` 为 `i32`）+ **129 个 typed `pub unsafe def llvm_c_*` 包装**。
7 个 `vela_*` 原始内存 helper 不与 LLVM-C 混放：它们在
`llvm_sys/src/vela_mem.vel`，导出 `vela_mem_*` 包装（仍是 int 地址）。
`llvm_shim` 依赖 `llvm_sys`，其内部 int 句柄表与 typed 句柄的唯一转换层是
`llvm_shim/src/abi_bridge.vel`（`sh_llvm_c_*`：int 句柄 -> `*mut T` 等，
`ptr_from_int`/`ptr_to_int` 仅在此处）；`llvm_backend` 不直接依赖/导入
`llvm_sys`，DAG 为 `llvm_backend → llvm_shim → llvm_sys`（`llvm_sys` 是叶子，
不需要 `core`）。`llvm_shim` 另有 92 个 Vela `unsafe def vshim_*`，其中 87 个
`pub` 被 llvm_backend 使用；driver 另有 1 个 `_exit` extern（私有，多文件程序中
按模块作用域改名、后端擦除 `$<file>` 后缀恢复 C 符号）。多文件程序里
`unsafe extern c def` 现在与其它顶层声明一样按模块私有（`name$<file>`）：
非 `pub` 的 raw 声明不能被其它模块 import 或按裸名调用，模块只能通过 `pub`
Vela 包装暴露 C；这是本切片对加载器/后端的语言级补齐，并有正反测试。
std 的 47 个
OS/C extern 已由 task-37（合并 `765ebc9`）全部收口到
`library/std/src/sys/windows.vel`，业务模块只调用安全、typed 的 `std.sys` API
（见 §2.5 与 `docs/FFI_SYS_BOUNDARY.zh-CN.md`）。没有引入任何 C 源码，也没有恢复
任何运行时 C。

> 历史注：§1/§4 等小节保留迁移当时的基线数字（8 包、130 个 extern 等）作为
> 审计记录；当前状态以本页 §2.1/§2.2、§2.7 与本节为准。

---

## 1. 审计：拼接时代（`63df312`）的真实数据

### 1.1 文件、体量与顶层声明

| 文件 | 行数 | 字节 | 顶层 def | 顶层 struct | 职责 |
|---|---:|---:|---:|---:|---|
| llvm_backend.vel | 15,742 | 760,292 | 361 | 1 (`LG`) | 唯一原生后端：lowering、ABI、`vl$*` 运行时 helper、async helper、对象写出 |
| checker.vel | 5,857 | 221,443 | 170 | 0 | 类型/所有权/FFI 安全检查、诊断 |
| interpreter.vel | 5,235 | 189,232 | 188 | 0 | 树遍历解释器、debugger、async/task 执行器 |
| parser.vel | 3,675 | 135,051 | 81 | 0 | 递归下降语法分析，写 AST 节点池 |
| llvm_shim.vel | 3,562 | 114,764 | 70 `def` + 142 `unsafe def` + 130 `unsafe extern c def` | 0 | LLVM-C 绑定 + `vshim_*` Vela 实现 |
| resolver.vel | 2,261 | 92,514 | 61 | 0 | 名字解析、scope/struct/enum/函数表构建 |
| generics.vel | 2,119 | 76,651 | 61 | 0 | 泛型模板单态化、trait/impl 分派改写 |
| driver.vel | 1,854 | 71,650 | 60 | 1 (`Load`) | CLI、模块装载、包上下文接线、LLVM 构建/链接 |
| state.vel | 1,131 | 51,399 | 275 | 1 (`VM`) | 共享常量、池布局、AST/类型表访问器、`VM` |
| lexer.vel | 970 | 31,843 | 24 + `main`/`dump_tokens` | 1 (`Ctx`) | 词法分析 + 独立 lexer 驱动（`# driver` 段） |
| dump.vel | 938 | 26,049 | 14 | 0 | AST / 诊断转储 |
| type_info.vel | 546 | 20,258 | 16 | 0 | 与后端无关的表达式/参数类型查询 |
| pkgctx.vel | 377 | 12,142 | 43 | 0 | 读取 `--pkg-context`，包限定 import 解析 |
| **合计** | **44,267** | **1,803,288** | — | — | — |

- **`import` 0 处、`from` 0 处、`pub` 0 处**（13 个文件全部如此）；所有顶层
  符号默认对整棵树可见。
- 顶层名字重复只有两组：`dump_tokens`、`main` 同时存在于 `driver.vel` 与
  `lexer.vel`。它们不是语言允许的重名：`link-compiler.vel` 在 `lexer.vel` 的
  `# driver` marker 处截断，丢掉 lexer 自带的驱动段，只保留 driver 的 `main`。
  也就是说，**拼接工具不仅合并了源码，还靠文本截断规避了加载器会拒绝的重名**。

### 1.2 拼接顺序与 `# driver` marker

`tools/link-compiler.vel`（178 行）是构建期文本拼接器：

1. 读 `compiler/src/lexer.vel`，在 `"\n# driver\n"` 处截断，取前半部分；
2. 依次读取 `state`、`parser`、`generics`、`resolver`、`checker`、`interpreter`、
   `type_info`、`llvm_shim`、`llvm_backend`、`dump`、`pkgctx`、`driver`，去掉
   尾部空白后用 `# ==== compiler/src/<name> ...` 横幅连接；
3. 写出 `build/compiler.vel`（生成物，不入库）；`--check` 比较是否过期；
4. `tools/build.vel` 再对这个单文件做 check → self-compile → 两代 `emit-llvm`
   IR 比较 → 晋升 `build/vela.exe`。

`lexer.vel` 尾部的 `# driver` 段是一个独立小程序（`dump_tokens`、`main`，读
`arg(1)` 的 `lex`/`count`）；它存在是因为 lexer 要能单独编译成 `vela-lexer.exe`。
`# driver` marker 因此同时承担了两件事：切出独立 lexer 入口，以及让拼接器丢掉
与 `driver.vel` 重名的 `main`/`dump_tokens`。两者都是"没有模块系统"的补丁。

### 1.3 真实的隐藏依赖（顶层符号跨文件引用）

按"在文件 F 的代码里出现、但声明在另一个文件 B"统计（标识符出现次数，去掉
注释；字符串字面量可能带来少量误报，量级不受影响；`main` 在注释中的出现已忽略）：

| 使用方 A | 被依赖方 B | 不同符号 / 出现次数 | 主要符号 |
|---|---|---:|---|
| checker | state | 154 / 1,634 | `nd_line` 138、`nt_get` 111、`unpack_kind` 99、`nd_kind` 93、`VM` 80 |
| checker | resolver | 19 / 84 | `type_kind`、`type_packed`、`sc_ckind`、`enum_of_row`、`sc_push` |
| checker | type_info / interpreter / driver | 4/26、2/11、2/2 | `expr_packed`；`find_method`/`find_field`；`loaded_before`/`decl_owner` |
| driver | state / lexer / pkgctx | 18/90、7/15、7/8 | `MEM_*`、`Ctx`、`pkg_ctx_load` |
| driver | checker/generics/resolver/interpreter/backend/dump/parser | 1–2 符号 | `ck_module`、`gen_expand`、`resolve_module`、`run_main`、`ll_emit_*`、`dump_module`、`parse_module` |
| generics | state / parser / resolver / lexer / checker / driver | 22/172、2/46、2/46、1/22、1/11、2/2 | `nd_*`、`new_node`/`ty_add`、`fail_kind`/`fail`、`Ctx`、`ck_int_text`、`decl_owner`/`decl_record` |
| interpreter | state / resolver / checker / type_info | 139/665、3/8、3/3、4/5 | `VM`、`K_*`、`fail`/`count_chain`/`find_variant`、`ck_*`、`is_async_fn`/`iter_*` |
| llvm_backend | state / interpreter / type_info / resolver / driver / shim | 142/1,326、4/205、10/91、5/64、2/46、87 distinct | `nd_*`、`trap` 180/`is_array` 23、`expr_*`、`fail`/`type_*`、`join`、`vshim_*` 1,433 次 |
| parser | lexer / state | 8/162、11/29 | `Ctx`、`tk_*`、`nd_nx`、`NK_*`/`FLAG_*` |
| resolver | state / checker / type_info / interpreter | 187/821、2/14、4/6、1/1 | `nt_put`/`VM`/`stb_put`、`ck_int_text`/`ck_quoted`、`expr_packed`、`is_array` |
| type_info | state / resolver / interpreter | 111/332、5/16、3/5 | `pack_kind`/`K_*`、`type_packed`/`enum_of_row`、`find_method`/`find_field` |
| dump | state | 4 / 8 | `nd_kind`、`lam_is_expr` |
| lexer, pkgctx, state | — | 0 | 叶子 |

`state.vel` 被 9 个文件引用，出现次数合计约 **5,077**；`llvm_backend → shim`
是另一条重边（87 个函数名、1,433 次调用）。这些不是"可选的整理"，而是真实的
耦合：若把每个文件直接当一个模块，`import` 会立刻被**循环依赖**拒绝：

- `checker ↔ resolver`（resolver 用 `ck_quoted`/`ck_int_text`，checker 用
  `type_kind`/`type_packed`/`sc_*` 等）；
- `resolver ↔ interpreter`（resolver 用 `is_array`，interpreter 用
  `fail`/`count_chain`/`find_variant`）；
- `checker ↔ interpreter`（checker 用 `find_method`/`find_field`，interpreter 用
  `ck_fits_kind`/`ck_kind_name`/`ck_int_text`）；
- `resolver ↔ type_info`（type_info 用 `type_packed`/`enum_of_row` 等，resolver 用
  `expr_packed`/`param_packed`）；
- `type_info ↔ interpreter`（`find_method`/`is_array` vs `iter_*`/`is_async_fn`）；
- `generics → driver → generics`（`decl_owner`/`decl_record` vs `gen_expand`）；
- `driver ↔` 每个阶段（`driver` 用各阶段入口，`checker`/`generics`/`backend` 用
  driver 的 `loaded_before`/`decl_owner`/`decl_record`/`join`）。

根因不是"文件分得不够细"，而是 **共享符号放错了层**：`trap`、`is_array`、
`find_field`/`find_method`/`find_main`、`fail`/`fail_kind`、`type_kind`/
`type_packed`/`enum_of_row`、`ck_int_text`/`ck_kind_name`/`ck_quoted`、
`decl_owner`/`decl_record`/`loaded_before`、`join` 等被留在最先实现它们的文件
里，后来被上层反向引用。**模块化的第一步是给这些符号找到正确的层，而不是给
文件加 `import`。**

### 1.4 无全局变量下的"共享全局表"

Vela **没有全局变量**，`struct` 也不能持有 `Array` 字段。编译器把这一点变成了
设计前提：所有共享状态都是调用图上的 `mut` 参数，池是固定长度数组：

| 池 | 类型/大小 | 用途 |
|---|---|---|
| `mem` | `Array[int, 4,429,824]` | 唯一的"arena"：作用域栈、函数/struct/方法表、enum 表、泛型表、模块装载表、包上下文、AST 节点第二 bank、调试状态 |
| `nd` | `Array[int, 2,621,440]` | AST 节点，stride 10 |
| `ty` | `Array[int, 1,048,576]` | 类型记录，stride 8 |
| `tk` / `tkf` / `flt` | `Array[int, 3,145,728]` / `Array[float, 524,288]` ×2 | token 流、每个 token 的浮点值 |
| `fmem` / `ipool` / `fpool` / `bpool` | 786,432 float / 2,097,152 int / 1,048,576 float / 33,554,432 u8 | 解释器值 cell 的浮点半边与数组元素池 |

`state.vel` 定义了所有 `MEM_*` 偏移、`VM`（57 个 `int`/`str` 字段的**位置构造**
struct，`vm_new()` 必须逐字段数零）、`Ctx`（parser 游标）、`LG`（LLVM 发射器
状态）、`Load`（模块装载结果），以及 `nt_get`/`nt_put`、`ft_get`/`ft_put`、
`stb_*`、`met_*`、`enb_*`、`vrb_*`、`vfl_*`、`ty_*` 等全部访问器。`nt_get`
在 `MEM_NT` 与 `MEM_NT2` 两个 bank 间分流（176,128 节点上限）。这是编译器
事实上唯一的"全局 session"；它不是一个对象，而是被 100+ 个函数按值/按 `mut`
签名显式传参。

**这决定了包边界的形态**：包拆分不能假装存在"编译器对象"来隐藏池；跨包函数的
参数仍然是 `nd`、`ty`、`mem`、`vm`。本轮没有引入任何伪装成封装的全局状态；
`state`/`support`/`modreg`/`tables`/`type_info` 作为底层包，把常量、结构布局和
查表 helper 集中起来，上层包只通过函数参数访问池。

### 1.5 Vela 模块/包系统实际支持什么（本轮实测）

在本轮构建基线（`63df312` 的 `build/vela.exe`）上，用真实的多文件程序验证：

- **文件 = 模块**，默认私有；顶层 `pub def`/`pub struct`/`pub enum`/`pub trait`
  导出；`pub` struct 的字段/方法逐个 `pub`；`pub unsafe def` 可用（`pub` 后
  递归解析到 `unsafe`，再把导出位写到 def 节点）。
- **`import M as alias`** 只建模块别名；**`from M import a, b as c`** 建本地绑定；
  `alias.f()` 与 `from` 两种形式都可用；`from` 对函数、struct、enum、trait、
  variant 都做 `pub` 检查。
- **跨模块 struct**：`pub struct` + `pub` 字段可从其他模块构造/访问；有非 `pub`
  字段的 struct 只能在其模块内构造；私有名字会得到明确 private 诊断。
- **原生与解释双路径**：多文件程序 `run`/`build` 均通过（`module_two_files` 等
  语料即此）；loader 把各文件声明按后序合并成**一个整程序**，顶层名字被改写为
  `name$<file>`，`from`/别名引用在各自文件内被改写成目标唯一名。
- **拒绝**：import 环（打印完整环）、跨文件重复顶层名、非根文件的 `main`、
  导入私有名字、未声明失败的模块。
- **限制**（真实存在，本轮没有假装解决）：
  - 只能**整程序编译**：每个编译单元是所有被 import 到的模块的并集；没有按包
    增量/独立目标文件；没有"包私有 `pub(crate)`"、没有 glob import
    （`from M import *`）、没有 re-export、没有 `use` 别名以外的符号转发。
  - 没有全局/静态可变量、struct 不能含数组 → 共享池只能走参数（§1.4）。
  - 顶层常量只能写成零参函数（`def K_INT() -> int`）；没有 `const` 项、没有
    模块级初始化块。
  - `pub` 是"包外也可见"的全公开；没有可见性分级。
  - 导入条目会各自生成 AST 节点；模块装载表有固定上限：`SRC_MAX 512`、
    `LDECL_MAX 4096`、`LPUB_MAX 4096`、`FPUB_MAX 8192`、`MPUB_MAX 8192`、
    `LSTK_MAX 64`；AST 节点上限 `NODE_MAX 262,144`、token 上限 524,288。
  - `unsafe extern c def` 不参与导出/导入改写，必须在模块内使用；这对
    `llvm_shim` 是合适的（所有 `LLVM*` 调用都在该模块内）。
  - `main` 只在根文件；因此 bin 入口必须是独立根文件（`src/main.vel`），库
    `driver.vel` 把入口命名为 `pub def vela_main()`。
  - 模块解析顺序固定：**同目录文件优先**，其次包命名空间（`import <pkg>` /
    `import <pkg>.<sub>`，直接依赖可见性，间接依赖不可见），最后 `std.*`；
    包归属按"导入文件路径 ↔ 包根路径"的最长前缀匹配，因此 context 里的包根
    与传给编译器的源文件路径必须保持同一套相对/绝对拼写（`vela-pkg` 生成的
    context 与它传给编译器的 `full` 路径满足这一点）。
  - 包上下文只由 `--pkg-context` 文件显式传入：编译器**不**读 `vela.pkg`；
    `run`/`debug` 模式还没有接 `--pkg-context`（`check`/`build`/`parse`/
    `emit-llvm` 本轮已接）。
  - `vela-pkg` 自己的 `mem` 仍是 `Array[int, 3741696]`（独立程序，不共享编译器
    的 4,429,824 布局）；这不影响包上下文文件的格式。

**为什么编译器此前仍在拼接？** 不是 Vela 的模块语法不够用（上面已证明够用），
而是：(a) 编译器源码从未被改写成模块：没有 `import`/`pub`；(b) 它现有的隐藏
依赖图有环，直接 import 会被拒绝；(c) 构建脚本、测试语料、golden digest 和
`build/compiler.vel` 这一生成物被写死；(d) 旧 seed 的 `build` 在写临时 `.ll`
时会二次调用自身 `emit-llvm`，不会把 `--pkg-context` 传下去，因此**旧 seed
无法直接构建包限定的编译器**（见 §4 的 seed 引导顺序）。这四条都是工程债，
不是语言缺特性。

---

## 2. 目标：workspace 包 DAG 与模块边界

### 2.1 包清单（`compiler/vela.pkg` 的 9 个成员）

workspace 根是 `compiler/vela.pkg`（虚拟工作区，`members` 按目录列出）；
每个成员有 `vela.pkg` 和 `src/`。**包的 lib 目标路径不必叫 `lib.vel`**，直接
指向该包的主模块文件；`import <pkg>` 加载声明的 `[lib] path`，
`import <pkg>.<rest>` 在 `<pkg>/src/<rest>.vel` 查找。

| 包 | lib 根（`[lib] path`） | bin | 包内模块 | 职责 / 输入 → 输出 | 直接依赖 |
|---|---|---|---|---|---|
| `core` | `src/state.vel` | — | `support.vel`、`modreg.vel`、`tables.vel`、`type_info.vel` | 编译器共享数据模型与查询：池布局/常量/`VM`/访问器；诊断与文本/路径 helper；装载器声明登记表；struct 字段/方法/main 查表；与后端无关的类型查询 | 无 |
| `lexer` | `src/lexer.vel` | `vela-lexer`（`src/main.vel`） | — | 源文本 → token 流（`tk`/`tkf`）+ `Ctx`；独立 lexer 是薄的 CLI 入口 | 无 |
| `syntax` | `src/parser.vel` | — | `parse_grammar.vel`（递归下降文法簇）、`parse_base.vel`（token 谓词/类型/节点 helper） | token + `Ctx` → AST 节点（`nd`）/类型记录（`ty`）/浮点表；入口 `parse_module`（根），`new_node`/`ty_add`（`parse_base`，generics 使用） | `core`、`lexer` |
| `sema` | `src/resolver.vel` | — | `generics.vel`、`checker.vel`（根：`ck_module`/`ck_expr`/`ck_stmt`…）、`check_own.vel`、`check_async.vel`、`check_helpers.vel`（`ck_fits_kind` 等 kind/比较/diag helper） | 泛型单态化 → 名字解析/表构建 → 类型/所有权/FFI 检查与诊断；公共入口 `gen_expand`、`resolve_module`、`ck_module` | `core`、`lexer`、`syntax` |
| `interp` | `src/interpreter.vel`（根：`run_main`/`dbg_exit`/`dbg_session`/`af_run_main`） | — | `interp_exec.vel`（执行/调用/async 回调簇）、`interp_values.vel`（值/数组/内置/步骤）、`interp_tables.vel`（常量/偏移） | 类型检查后的程序 → 解释执行；含 debugger、async/task 执行器；入口 `run_main`、`dbg_exit` | `core`、`sema` |
| `llvm_sys` | `src/llvm_sys.vel` | — | `vela_mem.vel`（7 个 `vela_*` 私有 `unsafe extern c def` + `vela_mem_*` 包装；**不是** LLVM-C） | **typed LLVM-C ABI 层**：12 个 opaque 句柄类型（空 marker struct）+ 129 个私有 `unsafe extern c def` + 129 个 typed `pub unsafe def llvm_c_*` 包装；按 LLVM 23.1.1 头文件逐项核对，句柄/字符串/out 参数全为 typed 指针；不依赖 `core` | 无 |
| `llvm_shim` | `src/llvm_shim.vel`（构建/查询类 `vshim_*`，含 `vshim_open`/`vshim_build_*`/`vshim_emit_object_buf`） | — | `abi_bridge.vel`（**唯一** int 句柄 ↔ typed 句柄转换层：`sh_llvm_c_*` 129 个一调用转发 + `sh_out_int`；`ptr_from_int`/`ptr_to_int` 只在这里）、`shim_helpers.vel`（状态/缓冲/错误/字符串 helper + 46 个 `vshim_*` 定义；`sh` 状态块地址作为首参） | **llvm-sys 适配层**：92 个 Vela `unsafe def vshim_*`（87 个 `pub` 被 llvm_backend 使用；46 个 `pub` 在根、41 个 `pub` + 5 个内部在 shim_helpers）；内部句柄表/状态块仍是 int，不是 typed 句柄重构 | `llvm_sys` |
| `llvm_backend` | `src/llvm_backend.vel` | — | `lg.vel`、`lower_expr.vel`、`lower_stmt.vel`、`emit_misc.vel`、`emit_async.vel`、`rt_async.vel`、`rt_support.vel`、`rt_helpers.vel`、`rt_io_os.vel`、`ir_builder.vel`（§2.6） | 已检查程序 → LLVM IR / COFF 对象（`ll_emit_ir`、`ll_emit_object`）；生成 `vl$*` 运行时 helper（mem/ptr/host/io/os/arena/rt/async）与 `vshim_*` 调用 | `core`、`llvm_shim` |
| `driver` | `src/driver.vel` | `vela`（`src/main.vel`） | `dump.vel`、`pkgctx.vel` | CLI 与模块装载/登记（`Load`、`rename_*`、`bind_alias`、`module_path`、`package context`）；构建/链接驱动（`lld-link`+LLVM-C.lib） | `core`、`lexer`、`syntax`、`sema`、`interp`、`llvm_backend` |

### 2.2 包级 DAG

```text
core (state, support, modreg, tables, type_info)      lexer (+bin vela-lexer)
  ^ ^ ^ ^         ^
  | | | |         |
  | | | +--> syntax <--+          syntax -> core, lexer
  | | +--> sema         |         sema -> core, lexer, syntax
  | |        ^          |
  | +--> interp         |         interp -> core, sema
  +----> llvm_backend   |         llvm_backend -> core, llvm_shim
              ^         |
              |         |
          llvm_shim     |         llvm_shim -> llvm_sys
              ^         |
              |         |
          llvm_sys      |         llvm_sys -> (none; no core needed)
                        |
                     driver       driver -> core, lexer, syntax, sema, interp, llvm_backend
```

边（由各包 `vela.pkg` 的 `[dependency.<name>]` 显式声明，全部是直接依赖）：

```text
core         -> (none)
lexer        -> (none)
llvm_sys     -> (none)
llvm_shim    -> llvm_sys
syntax       -> core, lexer
sema         -> core, lexer, syntax
interp       -> core, sema
llvm_backend -> core, llvm_shim
driver       -> core, lexer, syntax, sema, interp, llvm_backend
```

无环；`core`、`lexer`、`llvm_sys` 是叶子。只有 `driver` 知道所有阶段；
`llvm_backend` 不依赖 `sema`/`interp`/`driver`，也**不依赖/不导入** `llvm_sys`
（它只调用 `llvm_shim` 的 `vshim_*`；`llvm_sys` 只经 `llvm_shim` 的
`abi_bridge.vel` 被消费）。LLVM-C 的外部声明只存在于 `llvm_sys`；
`llvm_shim` / `llvm_backend` / 其它包都没有 `unsafe extern c def`
（`check-repository` 门禁，§3.3）。
`tests/cases/pkg/pkg_cli.vel` 与 `tests/fixtures/pkg/**` 继续使用同一套
`vela-pkg`/`vela.pkg`/`vela.lock` 规则；没有引入 Cargo 命名或 manifest 格式。

### 2.3 为什么是 9 个包，而不是 17 个或 3 个

- **不为包数而包**：`state`、`support`、`modreg`、`tables`、`type_info` 都只依赖
  `state`（或彼此单向），拆成 5 个包只会制造 5 个 `vela.pkg` 与锁条目，而它们
  共用同一组池布局常量与 `VM` 结构，彼此调用是热点；因此它们是一个包 `core`
  内的 5 个模块。同理 `generics`/`resolver`/`checker` 共享 AST/类型表与 scope
  布局，是一个包 `sema` 的 3 个模块；`dump`/`pkgctx` 只被 driver 使用，是
  `driver` 包内的模块。
- **包边界 = 独立变化与独立测试的边界**：
  - `core`：纯表/类型查询与诊断 helper；可以在合成的小 `mem`/`ty`/`nd` 数组上
    单测（`pack_kind`/`unpack_*`/`is_array`、`find_field`/`find_method`、
    `type_packed` 的族）。
  - `lexer`：零依赖；`vela-lexer` bin 独立构建、无编译器其余部分。
  - `syntax`：只依赖 `core`+`lexer`；`check`/`parse` 可单独验证。
  - `sema`：独立的 `vela check` 目标（每个包 lib 都被包工具 `--lib-root` 检查）。
  - `interp` 与 `llvm_backend`：共享 `sema` 之后的同一 IR 级数据，但互不依赖；
    可分别做差分测试（`run` 模式同时跑两者）。
  - `llvm_sys`：只承载 typed LLVM-C ABI（opaque 句柄、指针、字符串、out 参数），
    零依赖、无 Vela 语义，可单独逐项对照 LLVM-C 头文件审阅。
  - `llvm_shim`：Vela 的 `vshim_*` 语义层 + 显式 int 句柄桥（`abi_bridge.vel`）；
    它依赖 `llvm_sys`，但不依赖编译器任何语义；内部句柄表仍是 int，见 §2.5。
  - `driver`：集成层；任何对全部阶段的编排只应出现在这里。

### 2.4 包内多模块的分层规则

- 包内模块用**裸名** `from <module> import ...`（同目录优先解析），包外引用用
  **包限定名**（`from core import ...`、`from core.support import ...`、
  `from sema.checker import ...`）；`Ctx` 来自 `lexer`，`VM` 来自 `core`（包
  lib 根 `state.vel`）。
- 每个包只有一个 `[lib]` 根；`import <pkg>` 得到的是这个根模块的公开符号；
  `import <pkg>.<sub>` 得到子模块的公开符号。没有 re-export 语法，因此消费者
  必须显式导入它真正使用的子模块（清单即依赖审计）。
- 依赖方向：包内模块只能依赖同包更底层的模块或更底层包；`core` 的任何模块
  不得 import 上层包；`llvm_backend` 不得 import `sema`/`interp`/`driver`。
  这些规则可用 `check-repository` 静态检查（见 §3.3）。

### 2.5 FFI 分层：`llvm-sys` 与 `sys`

- **LLVM 绑定（`llvm_sys` + `llvm_shim` 两个包）**：`llvm_sys` 是独立的 typed
  LLVM-C ABI 包（`src/llvm_sys.vel`）：12 个 opaque 句柄类型（空 marker struct，
  都是 `*mut T` 的 pointee）、129 个**私有** `unsafe extern c def`（按 LLVM
  23.1.1 头文件逐项核对；size 档为 `iroutliner` 新增 4 个；指针/句柄为
  `*mut T`/`*const T`，`const char*` 为 `*const u8`，`char*` 为 `*mut u8`，
  `T**` 为 `*mut *mut T`，`size_t`/`uint64_t` 为 `int`（x64），`unsigned`/C 枚举/
  `LLVMBool` 为 `i32`，`double` 为 `float`）、129 个 typed `pub unsafe def
  llvm_c_*` 薄包装。7 个 `vela_*` 原始内存 helper
  不是 LLVM-C：它们在 `src/vela_mem.vel`（私有声明 + `vela_mem_*` 包装，仍是
  int 地址）。`llvm_shim` 依赖 `llvm_sys`，从 `abi_bridge.vel` 导入
  `sh_llvm_c_*`：这是 shim 内部 int 句柄/状态块（`sh: int`、`(module id << 32) |
  slot` 句柄表都在 `mem` arena 里）与 typed 句柄之间的**唯一**转换层
  （`ptr_from_int`/`ptr_to_int` 集中在此，带注释）；92 个 Vela `unsafe def
  vshim_*(sh: int, ...)` 分布在 `llvm_shim.vel`（46 个 `pub`）与
  `shim_helpers.vel`（41 个 `pub` + 5 个内部 helper），87 个 `pub vshim_*` 是
  唯一被 `llvm_backend` 调用的面（1,433 次引用）。`llvm_backend` 不直接依赖/
  导入 `llvm_sys`。这相当于 rustc 的 `llvm-sys` 绑定层，但拆成"typed ABI 包 +
  Vela 适配层"两步；它没有 C 源，`extern c` 声明由 Vela 自己承载，链接时向
  `LLVM-C.lib` 解析；`llvm_shim`、`llvm_backend` 及其它包不再有 `unsafe extern c
  def`。
  - **typed 化的真实范围**：外部 LLVM-C 声明与 `llvm_sys` 包装的指针/句柄/字符串/
    out 参数已全部 typed（`llvm_backend`/`llvm_shim` 生成的 IR 里 `LLVM*` 声明
    为 `ptr` 参数/返回值，不再是 `i64`）；`llvm_shim` 的**内部**句柄表、状态块
    字段、`sh`/`module` 句柄字仍是 `int`，经 `abi_bridge.vel` 转换。因此 I-06 的
    "内部 handle 全面 typed / 所有权类型系统化"与 I-07 的"删掉 x64 int 桥"（含
    7 个 `vela_*` 原始内存 helper、`std.sys` 的 47 个 extern、`usize/size_t` 等
    平台宽度类型、跨平台）**尚未完成**，见 `docs/FFI_BOUNDARY.zh-CN.md` 与
    `docs/FFI_SYS_BOUNDARY.zh-CN.md`。
- **编译器自己的 host 边界**：`driver.vel` 只有 1 个 `unsafe extern c def
  _exit`；核心编译路径没有其他 C 调用（运行期语义由 LLVM IR 生成）。
- **stdlib 的 OS/C 边界（task-37 已收口，合并 `765ebc9`；safety-api 合并
  `7ea5821`）**：47 个 `unsafe extern c def`（net 18、mem 15、sync 9、thread 3、
  fs 2）全部集中在 `library/std/src/sys/windows.vel`（std 里唯一允许
  `unsafe extern c` 的文件；声明本身私有，只暴露 `pub unsafe def win_*` bridge）。
  `library/std/src/sys/mod.vel` 是公开、typed 的 PAL 门面；业务模块 0 个 extern。
  safety-api 后 `std.mem` 的 `block/release/load_i64/store_i64/load_byte/
  store_byte/copy/fill` 与对应 8 个 `std.sys.mem_*` 是 `unsafe def`；`std.bytes`
  的 `text_at/store_text/load_u8/store_u8/append_bytes` 是 `unsafe def`、`Buffer`
  加私有 token 变 move-only；`std.sync` 的 `Channel` 是不透明 typed handle
  （私有 int raw、无安全构造/codec、invalid 安全返回错误），`channel_to_word/
  from_word`、mutex/condvar codec、`channel_free/mutex_free/condvar_free`、
  `mutex_unlock`、`condvar_wait`、`thread.join`、`net.shutdown` 为 `unsafe def`，
  `mutex_lock`/wake/`spawn`/`close_socket` 仍安全。unsafe 内部仍无运行期边界/
  悬垂/double-free/数据竞争检查。**不是“FFI 已成熟”**：`std.sys` 是标准库模块
  目录（`library/std/src/sys/`），还不是带 `vela.pkg` 的独立包，std 整体仍未
  包化；平台 ABI 仍只有 Windows；能力边界仍是词法 `unsafe` 上下文加人工契约；
  详见 `docs/FFI_SYS_BOUNDARY.zh-CN.md` 与 §4.6。
- 判定标准：编译器侧 **FFI 包 = `llvm_sys`（LLVM-C ABI）与 `llvm_shim`
  （Vela 适配层）**；std 侧 **FFI 层 = `std.sys` / `std.sys.windows`**（OS ABI）。
  两者都只做参数转交，不实现 Vela 语义；任何语言语义（检查、错误、并发、arena）
  仍由 Vela 源码或生成的 LLVM IR 承担。剩余 FFI 债：`llvm_shim` 内部 int 句柄
  表/状态块与 `abi_bridge.vel`、显式 `sh` 状态句柄、7 个 `vela_mem_*` int 地址、
  `size_t` 等 x64 int、无所有权/生命周期句柄类型、`std.sys` 的 47 个 extern x64
  int 指针（I-06/I-07 完整项未完成）；以及完整的安全引用/生命周期/Drop/部分移动/
  provenance/边界/切片（task-25 仍 in_progress：安全引用第一、第二切片已合入
  `c79dbc7`/`de21926`，含 `&T`/`&mut T`、`&place`、`*r` 读/写、保守词法借用检查、
  解释器 `interp_ref.vel` + LLVM 双路径、返回引用+单输入生命周期省略、`&*r`/
  `&mut *r` 重借用、`*r += v`、通过引用调方法，11 run + 42 refuse；仍缺 NLL/
  显式生命周期参数、多输入引用消歧、引用字段/聚合/闭包/全局、方法返回引用、
  Drop/部分移动等；typed raw pointers 已全 pointee 但无 provenance，越界/
  悬垂/双重释放 UB 仍未检测，数组/`str`/`bytes` 切片视图缺失；安全引用仍保守，
  不可宣称比 Rust 安全）。

### 2.6 `llvm_backend` 的包内拆分（Phase 3 第一刀，已交付）

`llvm_backend` 仍是一个包，但不再是一个模块：`llvm_backend.vel`（15,748 行）
拆成 **10 个模块 + `lg.vel`**。拆分不是按函数名前缀硬切——审计显示家族之间
有大量双向调用（例如 `ll_a_* → ll_*` 453 条、`ll_* → ll_emit_*` 16 条、
`ll_emit_* → ll_a_*` 47 条、`ll_rt_* → ll_*` 112 条），按前缀切会直接形成
import 环。实际做法：

1. 对 361 个顶层 `def` 建调用图（标识符使用；注释去掉、字符串保留）；
2. Tarjan 求强连通分量，缩点后按"调用者在前"拓扑排序；
3. 贪心分块（块预算 1,750 行，含函数前注释块），只把**同一 SCC** 的互相递归
   函数放在同一模块；
4. 每个模块重新生成 `from core...`、`from llvm_shim import ...` 和包内
   `from <module> import ...`；只给被别的模块引用的 def 加 `pub`；
5. `LG` 状态结构移到 `lg.vel`（`pub struct LG`，字段全 `pub`——跨模块构造与
   读写的代价，见 §5）；`ll_emit_ir`/`ll_emit_object` 仍在 lib 根
   `llvm_backend.vel`，`driver` 的 `from llvm_backend import ...` 不变。

交付的模块（行数含 import 与注释；上限由 `check-repository` 棘轮管控）：

| 文件 | 行数 | 内容 |
|---|---:|---|
| `lg.vel` | 332 | `pub struct LG`（发射器状态记录；全部字段 `pub`） |
| `llvm_backend.vel`（lib 根） | 1,231 | `ll_emit_ir`/`ll_emit_object`、`ll_program`/`ll_build`/`ll_function`/`ll_optimize` 等程序与函数级入口 |
| `lower_stmt.vel` | 1,736 | 语句 lowering（if/while/for/for-in/match/return/assign）、模式 helper、容量预留 pass |
| `emit_misc.vel` | 597 | 函数/数组声明、捕获槽、unpack、print 与 async-runner 发射 helper |
| `lower_expr.vel` | 2,162 | 表达式 lowering 簇（`ll_expr`/`ll_call_expr`/`ll_binop`/`ll_cmp`/`ll_unary`/`ll_try_expr`/`ll_construct`/`ll_variant_make` 及 async-call/await/combinator 发射）；一个 20 函数、2,062 行（拆分前口径）的 SCC |
| `emit_async.vel` | 1,706 | `ll_emit_async_helpers`、enum put/take、标量 helper、entry 辅助 |
| `rt_async.vel` | 1,748 | `ll_a_*`（Promise/Task/TaskGroup helper 体）、lambda/thunk 声明与签名 helper |
| `rt_support.vel` | 1,293 | 运行时支撑 helper（thunk/闭包分配、适配器、intern/文本、arena/host globals） |
| `rt_helpers.vel` | 1,757 | 句柄/错误/分配/pack/文本/整数 runtime helper 体、async buffer/cancel helper、range/ese helper |
| `rt_io_os.vel` | 1,745 | LLVM-C 声明/签名 helper、mem/ptr/io/os/output helper 发射器与 OS/文件/进程/panic helper 体 |
| `ir_builder.vel` | 1,617 | 小型 IR builder helper（`rt_*` 指令、block/ret/call/const/string/zero）与节点/类型 slot 常量 |

结果：除 `lower_expr.vel` 2,162 行外全部 **≤ 2,000 行**（原来的 15,748 行）；
`check-repository` 的 `lower_expr.vel` 过渡额度为 2,300。**诚实说明**：这 20 个
表达式 lowering 函数构成一个强连通簇（`ll_expr → ll_call_expr → ll_expr`、
async call ↔ combinator 等），不先重构调用形状就无法再切；把它拆到
≤ 2,000 需要后续的设计性改动，而不是机械移动。包内跨模块引用使 `pub` 面
变宽（如 `ir_builder.vel` 101 个 `pub def`、`rt_io_os.vel` 51 个），这是
"包内多模块共享私有实现的代价"——若按前缀硬切或把它们当独立包，会恶化成环
或重复代码；后续可在包内引入真正的 `pub(package)` 可见性后再收紧。

### 2.7 Phase 3b：`checker`/`interpreter`/`parser`/`llvm_shim` 的包内拆分（已交付）

方法同 §2.6：调用图（标识符使用）→ Tarjan SCC → 缩点拓扑序（调用者在前）→
1,750 行贪心分块；每块一个模块，块 0 留在原文件（`checker.vel`/`interpreter.vel`/
`parser.vel`/`llvm_shim.vel` 作为包内根，保持既有包外 import 的模块路径）；
每块重新生成外部 `from core…`/`from llvm_shim…` import 与包内 `from <module>…`
import；只给被别的模块引用的 def 加 `pub`（包括 `unsafe def`）。外部消费者按
符号落点改为从子模块 import（`interpreter → sema.check_helpers.ck_fits_kind`、
`generics → syntax.parse_base.new_node/ty_add`、`llvm_backend → llvm_shim.shim_helpers`
的 41 个公开 `vshim_*`）。**没有**改变任何函数的语义或 `pub` 面（只增不减的
`pub` 提取规则见 §5）。

| 原文件（行） | 现在（行） | 拆分 |
|---|---|---|
| `sema/src/checker.vel`（5,811） | `checker.vel` 1,742（根：`ck_module`/`ck_expr`/`ck_stmt`/`ck_binop`/`ck_block`/`ck_function`/`ck_match`/`ck_expect`/…）、`check_own.vel` 1,562（所有权 + extern/FFI + 声明/索引/成员 helper）、`check_async.vel` 1,764（`as_*`/`aw_*` async 检查、match 穷尽/诊断、条件检查）、`check_helpers.vel` 789（kind/比较适配/private field/`ck_fits_kind` 等） | 4 模块，全部 ≤ 2,000 |
| `interp/src/interpreter.vel`（5,169） | `interpreter.vel` 142（根：`run_main`/`af_run_main`/`dbg_exit`/`dbg_session`/`dbg_call_name`）、`interp_exec.vel` 2,202（`eval_expr`/`eval_call`/`exec_*`/`call_*`/`af_call_cb`/`af_do_builtin`/`af_drive_to_idle`/`enter_call`/`run_body`… 的**单 SCC 23 函数** 2,187 行）、`interp_values.vel` 1,752（值/数组/内置/模式 helper + debugger 步进/断点 + async 组/promise helper）、`interp_tables.vel` 1,115（常量/状态偏移 + 少量 helper） | 4 模块；`interp_exec.vel` 为紧 SCC 例外（额度 2,300） |
| `syntax/src/parser.vel`（3,678） | `parser.vel` 219（根：`parse_module`）、`parse_grammar.vel` 2,072（递归下降文法：`parse_expr`/`parse_additive`/…/`parse_stmt`/`parse_funcdef`/`parse_structdef` 等的**单 SCC 32 函数** 2,060 行）、`parse_base.vel` 1,411（token 谓词、`parse_type`/`parse_tparams`、`new_node`/`ty_add`、`parse_import`、`perr` 等） | 3 模块；`parse_grammar.vel` 为紧 SCC 例外（额度 2,200） |
| `llvm_shim/src/llvm_shim.vel`（3,562） | `llvm_shim.vel` 1,793（根：构建/查询类 `vshim_*` 46 个 `pub` + 少量 sh helper）、`shim_helpers.vel` 1,654（状态/缓冲/错误/字符串 helper + 另 46 个 `vshim_*` 定义：41 `pub` + 5 内部）、`llvm_c.vel` 661（130 个 `unsafe extern c def`：123 个 LLVM-C + 7 个 `vela_*` 原始内存 helper；+ 130 个 `pub unsafe def llvm_c_*` 薄包装） | 3 模块；`llvm_c.vel` 是唯一集中 LLVM-C extern 的文件（driver 另有 `_exit` 1 个） |

**`llvm_shim` 的前置约束（本轮修复的模块系统缺口）**：Vela 的
`unsafe extern c def` 不是可 import 的导出符号（loader 不把它计入跨模块
`pub` 名称，`from` 导入也拒绝/不解析它），所以"把 extern 声明留在模块 A、
其它模块直接调用"做不到。本轮没有改 loader/可见性语义，而是把 **全部 130 个
extern 声明集中到叶子模块 `llvm_c.vel`，并为每个 extern 生成一个同签名的
`pub unsafe def llvm_c_<name>` 薄包装**（无语义、只转交参数）；shim 的其余
模块只调用包装。`llvm_c.vel` 是编译器里唯一出现 `unsafe extern c def` 的文件
（`driver` 仍有 1 个 `_exit`）；llvm_backend 仍只通过 `vshim_*` 使用 shim。
`llvm_c.vel` 的 130 个包装全为 `pub unsafe def`（只被本包跨模块调用；不暴露给
包外）；`_exit` 仍在 driver。这也意味着 **FFI ABI 仍不是成熟设计**：指针/
handle 以 `int` 过 x86-64 C ABI、无句柄模型/平台层、`sh` 状态指针显式传递；
本轮只解决了"extern 不能跨模块"的组织问题。

仍然未做的同类工作：`generics.vel`（2,125 行）与 `resolver.vel`（2,022 行）
仍是单模块（超过 2,000，现额度 2,200/2,100）；`lower_expr.vel`（2,163）、
`interp_exec.vel`（2,202）、`parse_grammar.vel`（2,072）各自是一个强连通簇，
需先重构调用形状才能降到 2,000 以下；`checker`/`interpreter`/`parser` 的
模块划分是按 SCC 拓扑+行数预算得到的（不是按概念上的 types/own/ffi 边界手工
划分），模块名只是内容的近似标签，边界以头注释列出的函数为准。

### 2.8 import/pub 精度收口与 debugger 查找修正（小切片，已交付）

- 用**字符串/注释感知的标识符扫描**（普通字符串字面量与注释不算使用；`f`
  字符串的 `{...}` 插值表达式算使用；import 行本身不计入使用集）重新计算每个
  编译器模块的 `from ... import ...` 列表与顶层 `pub`：去掉未使用的导入名字
  **12 个**（13 个文件：checker 两处 `fail`、driver 的 false `dbg_exit`、shim
  一处等）与不再被其他文件使用的 `pub` **2 个**（`interpreter.dbg_exit`、
  `llvm_shim.vshim_shutdown`）；import 名字总数 **2,971 → 2,959**，顶层 `pub`
  声明 **1,157 → 1,155**。变化小是诚实的：初版生成本来就只对被别的文件引用的
  顶层符号加 `pub`；结构性"过宽"仍在——`VM`/`Ctx`/`LG` 的字段全部 `pub`（9 个
  模块直接读写 `VM`，`Ctx` 在 lexer 外被位置构造，`LG` 在后端各模块间共享），
  以及没有 `pub(package)`，所以模块间被引用的 helper 就是全局 `pub`。
- 修正多模块改名后的 debugger 查找：函数表中的顶层 def 名称是
  `dbg_exit$<file>`，driver 的 `find_function(..., "dbg_exit")`（用于
  `debug` 模式的 after-main 钩子）现在匹配精确名或 `<name>$` 前缀；
  driver 中仅出现在字符串里的 `dbg_exit` false import 随之删除。**诚实说明**：
  `tests/manifest.txt` 没有 debug 会话语料，此修复只有 `check`/自编译/fixpoint
  覆盖，未做端到端 debug 命令交互测试。
- 清理过时的模块系统注释：`syntax/src/parser.vel` 头部不再声称 "Vela has no
  module loader" / "`tools/link-compiler.vel` splices the parts"（改为当前
  `syntax` 包 lib 根 + `from ... import` 的真实模型，kind 40 import 节点描述
  改为 loader 消费而非拼接）；p3b 生成的子模块头里遗留的
  `build\p3b-stage\...` 路径改成 `compiler/pkgs/<pkg>/src/...`；注释里的
  `vm_state.vel`/`vm_main.vel`/`parts/*.vel`/`compiler/src/...` 旧路径、driver
  的 `link-compiler`/`link_selfhost` 叙述、lexer bin 入口的历史说明一并更新。
  只改注释；编译器二进制仍会因行号变化而改变（panic 行号/行表），所以这次
  重建了 seed 并重跑了 fixpoint 与全量套件。

### 2.9 checker 的 kind-family 健全性修复（typed handle 回归）

**现象**：task-37（ffi，合并 `765ebc9`）把 `std.net` 的句柄改为 typed handle 后，
一个用 `mut sock: int = -1`、在 `match net.Opened(handle) { sock = handle }`
里把 `Socket` payload 存进 `int` 变量的客户端能通过 `vela check`，却在
`vela build` 里被 LLVM 拒绝（`the callee takes ptr but the list has i64`）。最小
复现：`struct Socket { raw: int }`、`enum SocketResult { Opened(handle: Socket)
Failed(code: int) }`、`mut sock: int = -1; sock = handle`，或
`send_to(s: Socket)` 被 `send_to(sock)` 调用，或 `f(x: int)` 被 `f("hello")`
调用——`check` 都答 `ok`。更糟的是 `mut x: int = 0; s: Socket = S(1); x = s`
能通过 `check` 且 LLVM 构建成功、打印的是指针值（静默错编译）。

**根因**（两处，都在检查器，不在模块/包系统）：

1. `ck_kind_pair`（`check_helpers.vel`）是"绑定/赋值两侧 kind 家族必须一致"的
   唯一规则，但它在 `a` 或 `d` 不是 `ck_bind_scalar`（int 宽度、float 宽度、
   bool、str）时**直接 return**。于是 struct/enum/array 与 int 互赋全部放行；
   `ck_bind_scalar` 原是 10ce29c 为避免不可靠的 `K_BAD` 误拒而加的护栏，却把
   "已知但非标量"的 kind 也一起放过了。另外 `ck_value_kind` 对 enum/array 变量
   返回**未解包的 packed kind**（长度/shape 位在高位），与解包后的 `d` 不可能
   相等；对 struct/variant 构造调用返回 `K_BAD`。
2. 调用实参只经过 `ck_expect`，而 `ck_expect` 只处理 prelude `Option`/`Result`
   枚举期望（解析 `Result.Ok(x)` 的错误类型、报告 Option/Result 不匹配）。普通
   函数、方法、struct 构造参数声明在 param 节点的 packed 类型从未与实参比较，
   所以 `send_text(sock, part)`（`s: Socket` vs int）和 `f("hello")`（int 参数
   vs str）都被放行，直到 LLVM 的 `ll_adapt`/shim verifier 才报错。LLVM 后端的
   规则是：同 kind 直接过，int 宽度与 f32/float 宽度可 `ll_adapt`，函数值与 int
   可互转（`ll_adapt`: closure record 的 direct entry，供线程入口/C 回调地址），
   其余 kind 不匹配就是错误——检查器此前没有这条规则。

**修复**：

- `ck_kind_pair`：`K_BAD`（无法判定）仍然静默；`a == d` 通过；两边都是 int kind
  或都是 float kind 通过；否则拒绝。非标量对不上的诊断用新句子（"these are
  different types and Vela converts nothing implicitly"），标量家族不匹配保持
  原文（既有 golden 不变）。
- `ck_value_kind`：对名字/成员等表达式返回裸 kind（`unpack_kind`），并认识
  `S(...)`（struct 构造 → `K_ST`）与 `Variant(...)`（enum 构造 → `K_ENUM`）。
  struct 构造、字段读取等仍可能返回 `K_BAD`（保持"不知道就不说"）。
- 新增 `ck_arg_kind_ok(exp, v)`（`check_helpers.vel`）与调用点
  `ck_arg_check`（`checker.vel`）：对 `ck_packed` 能给出 packed 类型的每个实参
  比较声明参数类型。规则：int 宽度互相可、f32/float 互相可、`K_FN`↔`K_INT`
  可（对齐 `ll_adapt`）；struct 必须同 struct id（`unpack_len`）、enum 同 layout
  row、指针同 pointee kind 与 mut、数组同 array kind 与长度；`Future`/`Error`/
  `TaskGroup`/函数签名只比 kind（type index 在此 pass 不可靠）；`0`/`K_BAD`
  表示无法判定，保持静默；prelude `Option`/`Result` 期望仍由 `ck_expect` 报告
  （避免重复诊断）。方法调用跳过 receiver，与 `ck_call_params` 一致。
- `ck_kind_name`（`core/support.vel`）补齐数组、`f32`、函数、Future、Error、
  TaskGroup 的名字，诊断不再出现 `?`。
- 回归语料：`tests/cases/core/check_cases/handle_value_to_int.vel`
  （enum payload → int 绑定）与 `call_arg_int_for_handle.vel`（int 实参 →
  struct 参数）为 `refuse`，golden 在 `tests/golden/`；两者都只依赖纯语言
  struct/enum，避免诊断里的 `$file` 改名（std.net 的实际参数诊断会显示
  `Socket$1` 这样的内部名，本轮未改名的展示）。
- **未覆盖/仍开放**：`ck_kind_pair` 只比较裸 kind，struct↔struct 赋值不比较
  struct id（`mut b: B = a_value` 仍可能放行，LLVM 也只看 ptr）；结构体字段
  读取/数组元素/方法返回值等 `ck_packed` 给不出（0）的实参仍静默；泛型
  单态化后的函数参数按实例化类型检查，但 `Future` 等 payload type index 只比
  kind；绑定不检查 receiver、`?` 等特殊节点；`std.mem` 的 raw-address API 与
  裸 `int` 句柄（如 channel）仍是显式设计边界。检查器与 LLVM 的一致性是
  "kind 家族一致"，不是完整类型系统（无 struct 名义相等、无生命周期/所有权
  的完整健全性）。

---

## 3. 迁移路径与验收

### 3.1 已交付的 Phase 1：编译器的模块化（无拼接）

改动（相对 `63df312`）：

1. **解除隐藏环，按层归位 25 个共享符号**：

   | 新位置 | 从原文件移入的符号 | 理由 |
   |---|---|---|
   | `support.vel`（新，143 行） | `fail`/`fail_kind`/`fail_name`（resolver）、`trap`（interpreter）、`ck_quoted`/`ck_int_text`/`ck_kind_name`（checker）、`count_chain`（resolver）、`join`/`rstrip_sep`（driver） | 诊断、文本/路径、链长等与阶段无关的 helper；只依赖 `state` |
   | `modreg.vel`（新，54 行） | `decl_owner`/`decl_record`/`loaded_before`（driver） | 装载器声明登记表；checker/generics/driver 共用，避免 `generics↔driver` 与 `checker→driver` |
   | `tables.vel`（新，58 行） | `find_field`/`find_method`/`find_main`（interpreter） | resolver 写表、checker/type_info/interpreter/backend 读表；把 interpreter 从下层依赖中拿掉 |
   | `type_info.vel`（764 行） | `find_struct`/`find_enum`/`find_variant`/`enum_of_row`/`shape_of_type`/`struct_of_type`/`type_kind`/`type_packed`（resolver） | 类型查询集中到唯一的类型查询模块；checker/resolver/backend 都从这里取，解开 `resolver↔type_info` |
   | `state.vel`（1,143 行） | `is_array`（interpreter） | 纯 kind 谓词，与 `K_*` 常量同层 |
   | `llvm_backend.vel` | 不再需要 `trap`/`fail`/`type_*`/`find_*`/`join`/`is_array` 的反向依赖 | backend 的依赖面收敛为 `core`+`llvm_shim` |
   | `lexer_main.vel`（新，58 行） | lexer 的 `# driver` 段（`dump_tokens`/`main`） | 独立 `vela-lexer` 入口成为真正的 bin 程序；`lexer.vel` 不再内嵌驱动 |
   | `driver.vel` | 移除 `main` 之外的拼接假设；入口拆分见 Phase 2 | — |

2. **给每个模块加真实 `from ... import ...` 与最小 `pub`**。导入集合按"该文件
   代码中出现且声明在别处"的顶层名字生成；只有被别的模块引用的顶层声明才加
   `pub`（`state` 241、`support` 10、`modreg` 3、`tables` 3、`type_info` 22、
   `lexer` 9、`parser` 3、`llvm_shim` 87、`llvm_backend` 2、`dump` 1、
   `pkgctx` 7、`generics` 1、`resolver` 11、`checker` 2、`interpreter` 2；
   `vm_new` 等由 `VM` 使用而导出）。只被本模块使用的 helper 保持私有。`VM`
   与 `Ctx` 的字段全部 `pub`（跨模块直接读写；`Ctx` 还被 driver 以位置构造
   创建，规则要求全部字段公开）。**诚实说明**：导入分析按标识符出现生成，
   字符串字面量与行内注释可能带来少量"过度导入"（进而扩大 `pub` 面）；这不
   影响语义，但下一步应从解析后的名字/类型解析结果生成精确集合（§5）。

3. **driver 的三处构建前置修复**（否则包构建不可用）：
   - `--pkg-context` 现在对 `parse`、`emit-llvm` 也生效（所有加载模块的模式
     都能解析包限定 import；`--out` 只允许 `build`，`--lib-root` 只允许
     `check`）。
   - 构建不再二次调用自身 `emit-llvm` 写临时 `.ll`（移除 `write_ll` 与
     `needs_llvm_c(file)`）；"是否链接 LLVM-C.lib"改为读**已加载程序的源码
     文本**中是否出现 `LLVMContextCreate`。这同时适用于 raw build 与包构建
     （`--out` 跳过 `.ll` 落盘的旧路径会误判为"不需要 LLVM-C.lib"，现已修复），
     并省掉一次子进程重新解析。
   - 这使新编译器能够用 `--pkg-context` + 同一份源构建自己。

4. **`tools/link-compiler.vel` 删除**；`tools/build.vel` 直接
   `check compiler/src/driver.vel` → 用 seed `build` 它 → 把
   `compiler/src/driver.exe` 移入 `build/compiler.exe` → 两代 `emit-llvm`
   比较 → 晋升/按需重打包 seed。`build/compiler.vel` 不再生成。
   `tests/manifest.txt` 中 `build/compiler.vel` 的引用改为
   `compiler/src/driver.vel`；`ok`/`dumps`/`fixpoint`/`lex`/`parse` 中的
   `compiler/src/*` 路径保持可用。`dumps`/`lex`/`parse` 的 digest 因源码变化
   重新生成（`-UpdateDigests`）。

5. **验收（Phase 1，最终数值见 §6）**：`check`；IR fixpoint
   51,205,062 bytes identical；完整套件 460/0；`checkrepo` ok；seed 重新生成并
   记录 hash；无 `link-compiler.vel`、无 `build/compiler.vel`。

### 3.2 已交付的 Phase 2：`compiler/` workspace 包化

- 目录从 `compiler/src/<module>.vel` 变为
  `compiler/{vela.pkg, vela.lock}` + `compiler/pkgs/<pkg>/{vela.pkg, src/...}`：
  `core`（5 模块）、`lexer`（lib + `bin.vela-lexer`）、`syntax`、`sema`
  （3 模块）、`interp`、`llvm_shim`、`llvm_backend`、`driver`（3 模块 +
  `bin.vela`）。`compiler/src` 目录移除。
- 跨包 import 改为包限定（`from core import ...`、`from core.support import
  ...`、`from sema.checker import ...`、`from interp import ...` 等）；包内
  仍用裸名。每个包的 `vela.pkg` 只声明它实际 import 的直接依赖（§2.2）；
  `compiler/vela.lock` 由 `vela lock compiler` 生成并提交。
- `driver.vel` 的 `main` 移入 `driver` 包的 bin 目标 `src/main.vel`，库
  `driver.vel` 保留 `pub def vela_main()`；`symlink`/重导出均不需要。
- 构建走 Vela 自己的包工具：`vela check compiler`（内部由 `vela-pkg.exe` 为
  每个目标调用编译器并写 `--pkg-context`）→ 从包上下文以 seed 编译
  `driver/src/main.vel` → fixpoint → 晋升；随后用晋升后的编译器执行
  `vela-pkg` 的包构建（`--out` 路径）作为包构建冒烟并产出 `vela-lexer`；
  `build/compiler-pkg-context.txt` 作为测试用的稳定上下文副本。
- 测试运行器对 `compiler/pkgs/**` 的 `ok`/`parse`/`fixpoint` 用例自动追加
  `--pkg-context build/compiler-pkg-context.txt`；`lex` 仍按单文件语义。编译器
  源路径与 digest 更新到新布局。
- `check-repository` 更新：必需目录 `compiler/pkgs`；新增**模块行数棘轮**与
  结构门禁（§3.3）。

### 3.3 门禁（建议阈值与实现）

模块化的验收不只是"能编译"，还要防止退回大文件/大拼接：

1. **禁止拼接**：`tools/link-compiler.vel` 不存在；`build/compiler.vel` 不是
   输入（`build/` 下任何生成物都不入库）；`git grep` 不得再把
   `compiler/src` 作为编译器构建输入（历史文档/基线记录除外）。
2. **模块行数棘轮**（`tools/check-repository.vel` 已实现）：
   - 任何 `compiler/pkgs/**.vel` 文件超过 **2,000 行**即失败，除非列在
     `module_line_allowance` 的显式过渡名单：`lower_expr.vel` 2,300、
     `interp_exec.vel` 2,300、`parse_grammar.vel` 2,200（三个都是强连通簇，
     见 §2.6/§2.7）、`generics.vel` 2,200、`resolver.vel` 2,100（尚未拆的
     单模块）。名单内的文件**不得增长**（超过额度即失败），只能随后续拆分逐步
     下调/删除条目；其余模块上限 2,000。`checker`/`interpreter`/`parser`/
     `llvm_shim` 原有的 5,900/5,300/3,800/3,700 额度已随 §2.7 拆分删除。
   - 以后新增模块默认上限 2,000 行；Phase 3 完成后目标上限 1,500 行。
3. **依赖门禁**：每个包 `vela.pkg` 声明的 `[dependency.*]` 必须等于其源码
   import 的包集合（`vela lock`/`vela check` 的解析会拒绝未声明依赖）；包级
   import 图必须无环（加载器的 import 环拒绝已强制这一点）。建议后续在
   `check-repository` 中加入"禁止包级环 + `core`/`llvm_backend` 的禁用边"的
   清单检查。
4. **每个阶段必过**：`check compiler`、IR fixpoint（两代 `emit-llvm` 逐字节）、
   完整套件（当前 `6590f11`：570/0，1,010 captures）、`checkrepo`、`-RegenerateSeed` 后更新 `compiler/bootstrap/README.md`
   的 size/SHA-256；编译器源码改动必须同一提交更新 golden digest（`-UpdateDigests`
   只重写 lexer/parser 摘要）。

### 3.4 后续阶段（未在本轮完成，诚实列出）

- **Phase 3 — 大型包内模块拆分（`llvm_backend`、`checker`、`interpreter`、
  `parser`、`llvm_shim` 已交付；其余未做）**：`llvm_backend` 按 SCC 拓扑拆为
  10 模块 + `lg.vel`（§2.6）；`checker` 4 模块、`interpreter` 4 模块、
  `parser` 3 模块、`llvm_shim` 3 模块（`llvm_shim.vel`、`shim_helpers.vel`、
  `abi_bridge.vel`；`llvm_c.vel` 已随 llvm-abi 迁入 `llvm_sys` 包，§2.7 与文末
  附录）。剩余：`generics`（2,167）、`resolver`（2,058）的拆分；
  `lower_expr`（2,296）、`interp_exec`（2,300）、`parse_grammar`（2,109）三个
  强连通簇需先重构其相互递归形状才能降到 2,000 以下；去除行数过渡名单；
  导入/pub 从"使用方集合"改为精确的公共 API（并由 `check-repository` 对照
  `pub` 与外部使用），并引入 `pub(package)` 或等价的包内可见性以收紧模块间
  的 `pub` 面（后端 `ir_builder.vel` 101 个 `pub def`、`rt_io_os.vel` 51、
  shim `shim_helpers.vel` 119）。
- **Phase 4 — 仓库级 workspace**：`library/std` 迁移为带 `vela.pkg` 的 std
  包（`stdlib` 覆盖层保留）；`tools/` 的 `vela-pkg`、`build`、
  `check-repository`、`tests/run_tests` 成为包/bin；根 `vela.pkg` 统一整个
  仓库（workspace + lock）；`vela build` 直接产出 `build/vela.exe`。std 的
  47 个 extern 已由 task-37 收口到 `stdlib` 的 `sys` 模块（`sys/windows.vel`），
  但它仍是 `library/std/src` 下的模块而非带 `vela.pkg` 的包，std 整体包化仍属
  本阶段。编译性能：整程序加载的节点/表上限、增量
  模块/前端编译、`vela-pkg` 并行目标构建列入后续（当前构建/测试已有仅 Vela 的
  内容哈希缓存 `f777fa3`，覆盖 build.vel 驱动的构建/测试阶段，但**没有**模块级
  增量编译、stdlib/前端缓存或并行编译/构建；另见 ROADMAP 第 0 节）。
- **不追求**：把每个阶段/每个家族都变成包、复制 Cargo 命名、或为包数牺牲
  清晰度。包是独立职责与依赖边界的单位；文件是模块；两者都不允许回到
  "拼接成一个大文件"。

### 3.5 seed / 引导顺序（关键约束）

旧 seed（`63df312` 的编译器）的 `build` 通过二次调用自身 `emit-llvm` 写
`.ll`，且 `emit-llvm` 不接受 `--pkg-context`；因此**旧 seed 不能直接构建
包限定 import 的编译器**（无论 raw `build` 还是 `--out` 包构建，前者会卡在
子进程 `emit-llvm` 的模块解析，后者因 `.ll` 不存在而漏链 `LLVM-C.lib`）。
本轮的引导顺序因此是：

1. **Phase 1 的源码**（仍为 `compiler/src` 裸名模块，无包上下文需求）用旧
   seed 构建；交给它的 driver 已包含上述三处修复；通过 fixpoint 后
   `-RegenerateSeed` 产出"修复版 seed"（即 Phase 1 之后的 seed）。
2. **Phase 2 的包源码** 由"修复版 seed"用 `--pkg-context` 构建（它不再依赖
   二次 `emit-llvm`）；fixpoint 用同一份包上下文分别由 seed 与新编译器
   `emit-llvm` 比较；晋升后，新编译器自身的 `vela-pkg build compiler`
   （`--out` 路径）作为包构建冒烟。
3. 之后每个阶段照此循环：改源码 → check → 自编译 → fixpoint → 晋升 →
   （需要时）`-RegenerateSeed` → 记录 hash/size → 全量测试/checkrepo。

回滚：每个 Phase 是一个独立提交；回滚源码必须与 seed 一起回滚（旧源码只能
由旧 seed 或兼容 seed 构建）。**不要**用 Phase 2 后的 seed 去构建 `63df312`
的拼接源码（不兼容），也不要保留 `build/compiler.vel` 作为回滚手段；回滚走
git 提交而不是保留拼接生成物。

---

## 4. 本轮实际交付的第一步（可执行细节）

（Phase 1 已按 §3.1 落地；Phase 2 按 §3.2 落地。命令与证据见 §6。）

---

## 5. 风险、边界与诚实缺口

1. **共享全局表不能装进包对象**：Vela 无全局变量、struct 不含数组，`mem`/
   `nd`/`ty`/`tk`/`VM` 只能显式传参；包拆分不改变这一点，也不应该伪造
   session 对象。风险是签名长、`VM` 位置构造脆弱（新增字段只能追加）以及
   `nt_get`/`nt_put` 两 bank 布局；本轮未改池布局/上限，保持 fixpoint 语义。
2. **类型系统/可见性**：`VM`/`Ctx` 字段必须整体 `pub`（跨模块读写，`Ctx` 还
   被外部位置构造）；没有 `pub(crate)`，所以 `pub` 面对整个程序可见（包括
   包外）；`pub` 是"导出到任何导入者"，没有包私有层。字段私有性规则意味着
   若要隐藏字段，需要工厂函数（`vm_new` 已是工厂；本轮未把 `VM` 字段藏起来，
   因为 9 个上层函数直接读写）。
3. **导入/pub 的精度**：§2.8 已用字符串/注释感知的标识符扫描重算，去掉 12 个
   未使用导入与 2 个不再跨文件使用的 `pub`；它仍是词法级（不是解析/名字解析
   级）近似：`f` 字符串嵌套插值、宏/反射这类未来构造可能漏算；`VM`/`Ctx`/`LG`
   字段全部 `pub` 是结构性的（跨模块直接读写/构造），在没有 `pub(package)` 与
   session 封装之前无法收紧；包内共享 helper 的 `pub` 是"确被引用"的宽
   （`shim_helpers.vel` 119、`ir_builder.vel` 101、`interp_tables.vel` 77）。
   下一轮：引入包内可见性，并把字段访问改为工厂/访问器后再隐藏字段。
4. **包上下文与路径拼写**：包归属按导入文件路径与 context 里包根的最长前缀
   匹配；如果调用者用绝对路径而 context 是相对路径（或反之），包导入会报
   "outside every loaded package"。`vela-pkg` 生成 context 与传参是一致的；
   手写 `--pkg-context` 时须保持同一工作目录/拼写。`run`/`debug` 未接
   `--pkg-context`（编译器源不在解释器里跑；包命令的解释路径仍是既有缺口）。
5. **表与池上限**：模块 import 会给每个文件增加导入节点与 `LDECL`/`LPUB`
   条目；当前 17 模块规模远低于 `LDECL_MAX 4096`/`LPUB_MAX 4096`/
   `FPUB_MAX`/`MPUB_MAX`，节点池仍有 headroom；但继续无节制 `pub`/import
   或拆分更多模块时需监控 `NODE_MAX 262,144`、`SRC_MAX 512`、token 上限
   524,288（`check` 已在 3 秒内完成，真正的上限由自编译暴露）。
6. **构建性能/内存**：本轮删掉了 `build` 的二次 `emit-llvm` 子进程，但整程序
   加载/解析仍是多文件全量（每个编译单元都要读全部模块）；fixpoint 仍需两次
   IR 生成。实测见 §6；没有增量编译/并行目标构建（沿用 `vela-pkg` 的串行
   语义），`compiler/build` 产物与临时上下文在 `.gitignore` 中。
7. **模块系统能力缺口**：无 re-export/glob import/`pub(crate)`/`const` 项/
   静态变量；`pub` variant 继承 enum 可见性；`from` 绑定是文件级改写（局部
   变量同名会被一致改名，语义不变）；`extern c` 不能跨模块导入（因此
   `LLVM*` 只能留在 `llvm_shim` 内部，这正好强制了 FFI 隔离）。
8. **测试/工具链债务**：`tests/manifest.txt` 的 compiler 源用例现在依赖
   `build/compiler-pkg-context.txt`（由 build 生成；`-TestOnly` 需先有一次
   构建）；digest 锁随源码变化而更新；`dumps vm` 的 `parse` 现在输出整棵
   多模块程序的 AST 摘要而非单个链接产物，digest 数值变化是预期的。`vela-pkg`
   自己的 `mem` 布局（3,741,696）与编译器（4,429,824）不同步，是既有事实；
   `pkg_cli` 等包测试未改动语义。
9. **仍未拆完/仍偏大的模块**：包内拆分之后，>2,000 行的文件只剩
   `interp_exec.vel` 2,202（23 函数单 SCC）、`lower_expr.vel` 2,163（20 函数
   单 SCC）、`parse_grammar.vel` 2,072（32 函数单 SCC）、`generics.vel` 2,125
   （尚未拆）、`resolver.vel` 2,022（尚未拆）。前三个是强连通簇，机械移动无法
   再切，需先重构调用形状（例如 `ll_expr ↔ ll_call_expr`、递归下降的
   `parse_expr → … → parse_atom → parse_expr`、`eval_expr ↔ exec_* ↔ af_*`）；
   后两个可按下一次切片拆分。包内跨模块引用使 `pub` 面变宽（`ir_builder.vel`
   101 个 `pub def`、`rt_io_os.vel` 51、`shim_helpers.vel` 119、`check_async.vel`
   46、`interp_tables.vel` 77），因为 Vela 没有 `pub(package)`，`pub` 对整个
    程序可见。`llvm_c.vel` 的 130 个 extern（123 个 LLVM-C + 7 个 `vela_*`）+ 包装
    （driver 另有 `_exit`）说明"extern 不能跨模块"是用包装层绕过的，不是语言
    设计上的解决；x64 int 指针桥/ABI 仍是债。
   std 的 47 个 extern 已由 task-37（合并 `765ebc9`）收口到
   `library/std/src/sys/windows.vel`，业务模块 0 extern / 无 unsafe，经 `std.sys`
   安全门面调用；但 `std.sys` 仍是模块（不是 `vela.pkg` 包），平台仍只有
   Windows，能力/所有权仍是词法 `unsafe` 加人工契约。仓库级 workspace/std 包
   未迁移；这些都在 §3.4 的 Phase 3/4。
10. **回滚**：见 §3.5。另：本轮删除了 `tools/link-compiler.vel`；需要旧拼接
    路径时只能从 `63df312` 之前的提交恢复，不能靠保留 `build/compiler.vel`。

---

## 6. 验收证据（命令与实测）

```powershell
# 阶段一（模块化 + seed）
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Quiet -RegenerateSeed
.\build\build.exe -TestOnly -UpdateDigests -Quiet
powershell -ExecutionPolicy Bypass -File tools\check-repository.ps1

# 阶段二（包工作区）
.\build\vela.exe check compiler
.\build\vela.exe build compiler            # Vela 包构建路径（--out）
.\build\vela.exe lock compiler --check
# 手工复核：两代 IR 在 compiler/build/.vela-pkg-context.txt 上逐字节一致
```

实测记录（`team/arch`，2026-12-28）：

- **Phase 1（`compiler/src` 真实模块树）**：`check compiler/src/driver.vel`
  （旧编译器检查 46k 行模块源码）通过；用旧 seed 自编译并比较 IR：
  **51,205,062 bytes identical**；`-RegenerateSeed` 产出模块化 seed（gzip
  2,552,975 字节，SHA-256
  `4DF01E4F059408A5575FAD8663E38F598B785C910BA84EC5876C37131D75FEA4`）。
  阶段一单独跑全量套件时暴露了两处**测试基础设施**问题（不是语言/模块语义
  问题）：录制 digest 时同时改了 `tests/run_tests.vel`；以及 `fixpoint` 用例
  在 `compiler/src/` 原地运行自己构建的编译器，找不到只有 `build/` 才有的
  `LLVM-C.dll`（exit 0xC0000135，stderr 为空）。两处修复已包含在最终树：
  digest 在改动完成后重录；fixpoint 把生成的编译器复制到 `build/` 再运行。
- **Phase 2（`compiler/` 8 包 workspace）**：
  - `vela-pkg check compiler --locked`：全部 8 个包的 lib + 2 个 bin
    （`driver::vela`、`lexer::vela-lexer`）检查通过；
  - 用模块化 seed + `--pkg-context` 自编译
    `compiler/pkgs/driver/src/main.vel`，两代 `emit-llvm` 对同一包入口比较：
    **51,230,027 bytes identical**（含 `pkg_owner` 分隔符无关修复）；
  - seed 重生成：gzip **2,553,854 字节**，SHA-256
    `31A26121B0121A214DB3E8598B19236082D4A89CEAB3A42ED31D528384FD6ECF`；
    解压 `build/vela.exe` **7,919,616 字节**，SHA-256
    `019425C4F59D8FC23E4A0C256FCA13C777282C268C546B6DAC19B59A0FDABD20`；
  - 包构建冒烟 `vela-pkg build compiler --target-dir build/pkgbuild --locked`
    通过（`--out` 路径、不落 `.ll`；产出 driver bin 与 `vela-lexer`）；
  - `pkg_owner` 修复前，`parse`/`fixpoint` 用 manifest 的 `/` 路径配合
    vela-pkg 的 `\` 路径上下文报 `package 'sema' is not visible: ...
    is outside every loaded package`；修复是让包归属的前缀匹配对分隔符
    不敏感（`pkg_slash` + 归一化后比较），不涉及语义放松；
  - Phase 1/2 树上的完整套件是 **459/460**（唯一失败：`fixpoint` 用例在
    `compiler/pkgs/driver/src/` 原地运行自编译产物，找不到只有 `build/` 才有
    的 `LLVM-C.dll`；已由 §6 开头的 runner 修复解决，过滤重跑 1/1 通过）；
    digest（62 条）重录后 62/62。最终 460/0 在 Phase 3 树上全量确认（见下）；
  - `checkrepo`：`compiler/pkgs` 布局门禁 + 模块行数棘轮通过；无 C/C++ 源。
- **Phase 3（`llvm_backend` 包内家族模块拆分）**：
  - 361 个 `def` 的调用图 SCC 缩点 + 拓扑排序 + 1,750 行贪心分块 → 10 模块 +
    `lg.vel`（§2.6）；`vela-pkg check compiler --locked` 通过；
  - 全量构建：**IR fixpoint 51,229,561 bytes identical**；`-RegenerateSeed`
    产出 gzip **2,558,972 字节**，SHA-256
    `6811AFE5AA631AB8BAE8378D07FCEC82925CA30C7380497A7500C0144E5D39A2`；
    解压 `build/vela.exe` 7,919,616 字节，SHA-256
    `8C3A867AEAEF90225741FB50BD8FF481B906A4494A483C7E4EC3AEDB80ED60BE`；
    包构建冒烟 `vela-pkg build compiler`（`--out`、`--locked`）通过；
  - **完整套件 460 passed / 0 failed（460 checks，868 captures，含
    `selfhost_fixpoint`）**；`checkrepo` ok，**1,039 tracked files**（`compiler/pkgs`
    布局 + 行数棘轮：`lower_expr.vel` 2,300 额度，其余模块 ≤ 2,000 或为既有
    过渡额度）；
  - 过程中另一次全量运行（Phase 2 树、修复后）是 459/460，失败项是
    `fixpoint-g2.exe` 复制用了 `/` 路径（`cmd copy` 不接受），改为
    `win_path()` 转 `\` 后过滤重跑 1/1；最终树 460/0 已确认。
- **Phase 3b（`checker`/`interpreter`/`parser`/`llvm_shim` 包内拆分）**：
  - `checker` 4 模块、`interpreter` 4 模块、`parser` 3 模块、`llvm_shim` 3 模块
    （`llvm_c.vel` 130 extern + 130 包装、`shim_helpers.vel`）（§2.7）；
    `vela-pkg check compiler --locked` 通过；没有触碰 `library/std/src`；
  - 全量构建：**IR fixpoint 51,290,871 bytes identical**；`-RegenerateSeed`
    产出 gzip **2,560,859 字节**，SHA-256
    `5BC9178F61BEA8C8E441ECC56159C54C67C4945FA33B4D45CED993C063844003`；
    解压 `build/vela.exe` **7,924,736 字节**，SHA-256
    `40E62207A9B63175F32E1942ED811F26509B139091CA8C4D9F5E6569FB4F94C8`；
    包构建冒烟 `vela-pkg build compiler --out` 通过；
  - **完整套件 460 passed / 0 failed（460 checks，868 captures，含
    `selfhost_fixpoint`）**；digest 62 条重录后 62/62；`checkrepo` ok，
    **1,052 tracked files**（`checker`/`interpreter`/`parser`/`llvm_shim` 旧额度
    已删除；`lower_expr.vel`/`interp_exec.vel` 2,300、`parse_grammar.vel`/
    `generics.vel` 2,200、`resolver.vel` 2,100）；
  - 行数表（before → after）：checker 5,811 → 1,742+1,562+1,764+789；
    interpreter 5,169 → 142+2,202+1,752+1,115；parser 3,678 →
    219+2,072+1,411；llvm_shim 3,562 → 1,793+1,654+661；编译器共 38 个 `.vel`
    模块（~45,248 全行 / ~43,642 非空行）；
  - 外部消费者 import 更新：`interpreter → sema.check_helpers.ck_fits_kind`、
    `generics → syntax.parse_base.new_node/ty_add`、`llvm_backend → llvm_shim`
    根（46 个 `vshim_*`）+ `llvm_shim.shim_helpers`（当时 42 个；import 精度
    收口后当前为 41 个公开 `vshim_*`）。
- **Phase 3c（import/pub 精度收口 + dbg 查找修复，§2.8）**：
  - 字符串/注释感知扫描重算 import/pub：import 名字 2,971 → 2,959、顶层 `pub`
    1,157 → 1,155（去 12 个未使用导入 + 2 个不再跨文件使用的 `pub`）；
    `find_function(..., "dbg_exit")` 增加 `<name>$` 前缀匹配，去掉 driver 的
    false `dbg_exit` import；
  - 全量构建：**IR fixpoint 51,317,458 bytes identical**；`-RegenerateSeed`
    产出 gzip **2,561,787 字节**，SHA-256
    `3026913A4A2C2F99AADF7D7006C8510A0F8A6740F2C606755BB30CCE43F39833`；
    解压 `build/vela.exe` **7,928,320 字节**，SHA-256
    `3692BE95D6D6A9AB43381ACFB76EE84DDA9FF3FF3558BC0978CCBD702073382B`；
    包构建冒烟通过；
  - 完整套件 **460 passed / 0 failed**（460 checks，868 captures）；digest 62 条
    重录 62/62；`checkrepo` ok，**1,052 tracked files**；`library/std/src` 未触碰；
  - 未做端到端 debug 会话测试（语料无 debug 模式）；精度仍是词法级近似（见 §5）。
- **Phase 3b 收尾（检查器类型一致性 + vela-pkg 数组参数，最终树）**：
  - 检查器修复：`ck_arg_kind` 对 async 调用返回 `K_FUTURE`；`ck_arg_kind_ok` 比较
    指针 pointee 并允许 `*mut T` → `*const T`、拒绝反向；新增 `ck_arg_check` 补齐
    调用参数 kind 一致性（`int` 不能冒充 typed handle），同时 `extern c` 调用保留
    `ck_extern_call` 自己的诊断；`ck_kind_pair` 比较非标量 kind；附两个负向回归
    （`call_arg_int_for_handle`、`handle_value_to_int`）；
  - `tools/vela-pkg.vel`：`pkg_named_targets` / `pkg_bad_ambiguous` 的 `out/arr`
    参数与调用方缓冲统一为 `Array[int, 512]`（新检查器抓到的真实类型不一致）；
  - 最终验证：fixpoint **51,378,068 bytes identical**；全量 **462 passed / 0 failed**
    （462 checks，870 captures，含 `selfhost_fixpoint`）；checkrepo ok（**1,056
    tracked files**）；seed 2,564,457 字节（SHA-256 `397823F3CD84DCCE877DAA82BAEA6C0D1F34AA5D64D08DB85CBCDF3BD72AE502`），
    由已验证 stage2 用 `tools/seed.ps1 pack` 重打包并做 inflate 往返哈希核对（解压
    7,933,440 字节 SHA-256 `CF9F1F5C95154726B78658EAEB11BF7018CF95FD8D5F508873B7563A2FEB27ED`）。
- **构建顺序注意**：旧 seed 不能直接构建包限定 import 的源码；阶段一用旧 seed
  构建“模块树 + 修复过的 driver”，重打包得到模块化 seed，阶段二再由它构建
  workspace。`pkg_owner` 修复后必须再重打包一次 seed（最终 seed 如上）。
- **未测/未做**：没有增量编译、并行目标构建、按包独立目标文件；没有在非
  Windows 上验证（路径/ABI 假定仍是 Windows x64）；`generics`/`resolver`
  尚未拆；`interp_exec`/`lower_expr`/`parse_grammar` 强连通簇尚未重构到
  2,000 以下；import/pub 已按字符串/注释感知扫描收紧一次，仍是词法级近似，
  `VM`/`Ctx`/`LG` 字段全 `pub` 与无 `pub(package)` 的问题未解；std 的 47 个
  extern 已由 task-37 收口到 `std.sys`（`sys/windows.vel`，合并 `765ebc9`），
  但 std 整体包化、`sys` 成为独立 `vela.pkg` 包、非 Windows 平台层、增量/并行
  构建未做（见 §3.4）；编译器侧 typed `llvm_sys` 第一切片已落，但 `llvm_shim`
  内部 int 句柄表/状态块与 `abi_bridge.vel` 仍是剩余 int 桥；完整安全引用/
  内存模型（task-25 in_progress，第一切片已合入）仍是开放债。

## 附：typed raw pointer 模型（task-25 第一阶段，team/ptr-model）

- **新模块**：`compiler/pkgs/sema/src/check_ptr.vel`（指针原语检查、place 规则、指针赋值规则）与
  `compiler/pkgs/llvm_backend/src/lower_ptr.vel`（全部指针 lowering helper：load/store/offset/
  alloc/realloc/memcpy/memmove/alignment/cast）。`checker.vel` 经 `ck_ptr_call` 委托；
  `lower_expr.vel` 经 `is_ptr_builtin(b)` 分派，`ll_ptr_addr_of` 复用既有字段/元素地址 lowering。
- **类型表示**：`K_PTR` packed kind 的 payload 为 pointee 描述符 id*2+mut；描述符表
  `MEM_PTRD()`（`mem` 1,440,000，16384 条）按值规范化保存完整 pointee packed kind，使嵌套指针、
  struct 数组、函数类型 pointee 不再受 30-bit inline payload 限制。`core/type_info.vel` 的
  `type_packed`/`expr_packed` 与 `generics.vel` 的 `gen_ty_key`/`gen_ty_key_self`/`gen_subst_type`
  均处理指针；`expr_packed` 对 struct 数组名重建 canonical elem row（去除 checker mut bit 污染）。
- **布局**：`llvm_shim` 新增 `LLVMABIAlignmentOfType`/`LLVMOffsetOfElement` 绑定与
  `vshim_type_align`/`vshim_type_field_offset`；`ptr_size_of`/`ptr_align_of`/`ptr_offset`/
  `ptr_is_aligned` 使用 LLVM 数据布局（struct 填充、数组 stride 精确）。
- **边界**：全部 20 个原语只在 `vm.unsd>0` 可用；`ptr_addr_of_mut` 要求根绑定 `mut`
  （编译器中 `llvm_shim.vel` 一处 `ptr_addr_of_mut(idx)` 的 `idx` 因新规则改为 `mut idx`）；
  `ptr_store` 的 `int→i32/u8` 运行期范围检查；解释器以 `is_ptr_builtin` 统一 trap（native-only）。
- **验证**：`-Dev` 重建与正常 `tools\build.ps1 -Quiet` 通过；IR fixpoint 52,008,016 字节一致；
  全量 480 passed / 0 failed（480 checks，895 captures，含 selfhost_fixpoint 与 stdlib
  memory_text_linear）；checkrepo ok（1,096 tracked files）；seed 2,592,803 字节
  （stage2 重打并 inflate/repack 往返哈希核对）。docs/MEMORY_MODEL.zh-CN.md 记录当前事实、
  合同与未完成项（provenance/边界检测、安全引用/借用/生命周期、切片、volatile/atomics、
  Send/Sync 等仍开放；该附录的“全量 480/0、seed 2,592,803”是 ptr-model 当时
  的历史验证，当前门禁见文末附录）。`std.mem` 裸 int 地址 API 在 safety-api
  之后已改为 `unsafe def`（安全代码不能调用，但 unsafe 内部仍无边界检查）。

## 附：typed `llvm_sys` ABI（I-06/I-07 第一切片，`team/llvm-abi`，基于 main `c4d0c86`）

- **新包** `compiler/pkgs/llvm_sys`（`vela.pkg`、`src/llvm_sys.vel`、`src/vela_mem.vel`；无依赖、不依赖 `core`）：
  - `llvm_sys.vel`：**12 个 opaque 句柄类型**（空 marker struct：`LLVMContext`、`LLVMModule`、`LLVMType`、`LLVMValue`、`LLVMBasicBlock`、`LLVMBuilder`、`LLVMTarget`、`LLVMTargetMachine`、`LLVMTargetData`、`LLVMAttribute`、`LLVMPassBuilderOptions`、`LLVMError`）；**125 个私有 `unsafe extern c def`**（**本切片当时为 125；当前 129——size 档新增 `LLVMGetFirstFunction`/`LLVMGetNextFunction`/`LLVMCountBasicBlocks`/`LLVMGetValueName2`，见文末当前基线附录**；按 LLVM 23.1.1 `llvm-c/{Core,Target,TargetMachine,Analysis,Error,Types}.h` 与 `llvm-c/Transforms/PassBuilder.h` 逐项核对；旧文档 130/123 计数有误；5 个 `LLVMInitializeX86*` 来自 `Target.h` 的 `LLVM_TARGET(X86)` 宏展开）；**125 个 typed `pub unsafe def llvm_c_*` 包装（当时；当前 129）**。
  - 指针/句柄类型：`LLVMContextRef` → `*mut LLVMContext` 等；`const char*` → `*const u8`；`char*` → `*mut u8`；`T**` → `*mut *mut T`；句柄数组/参数数组 → `*mut *mut T` + 计数；`size_t*` → `*mut int`。标量：`unsigned`/C 枚举/`LLVMBool` → `i32`；`size_t`/`uint64_t`/`unsigned long long` → `int`（x64）；`double` → `float`。
  - `vela_mem.vel`：7 个 `vela_*` 原始内存 helper（`vela_alloc` 等，私有 `unsafe extern c def` + `vela_mem_*` 包装；非 LLVM-C，仍是 int 地址）。
  - 包 DAG：`llvm_backend → llvm_shim → llvm_sys`；`llvm_backend` 不依赖/导入 `llvm_sys`；`llvm_shim/vela.pkg` 新增 `[dependency.llvm_sys] path = "../llvm_sys"`；`compiler/vela.pkg` members 增加 `pkgs/llvm_sys`；`compiler/vela.lock` 由 `vela-pkg lock compiler` 重生成（9 包）。
- **`llvm_shim` 适配**：`llvm_shim/src/llvm_c.vel` 删除；`abi_bridge.vel`（新）是 shim 内部 int 句柄/状态块 ↔ typed 句柄的唯一转换层：125 个 `sh_llvm_c_*` 一调用转发 + `sh_out_int`；`ptr_from_int`/`ptr_to_int` 只在此文件（7 个 `h_*` helper + `sh_out_int`）；`llvm_shim.vel`/`shim_helpers.vel` 的 288 个调用点改为 `sh_llvm_c_*`/`vela_mem_*`；`vela_*` 调用改为 `vela_mem_*`。内部 int 句柄表/状态块**未重构**。
- **语言级补齐（多文件 extern 作用域）**：`driver.vel` 的模块作用域改名 pass 现在也把 extern c 声明改名成 `name$<file>`；`llvm_backend/src/rt_support.vel::ll_fn_name` 对 extern 擦除 `$...` 后缀恢复 C 符号名；`check_async.vel::ck_c_name` + `check_own.vel::ck_extern_conflicts` 按 C 符号名比较原型和拼写诊断。结果：非 `pub` raw extern 不能被其它模块 `from M import`（`cannot import private function ...`）也不能裸名调用（`undeclared name ...`）；`pub` Vela 包装仍可正常导入/调用。
- **测试/门禁**：新增 7 个 manifest 用例（`typed_ffi_opaque` native：真实 C `getenv`/`strchr`/`strlen`/`strtoul` 返回/接收 `*mut`/`*const` 不透明句柄、`*mut → *const`、C `char **` out 参数；`opaque_ptr_mismatch_refuse`、`opaque_ptr_const_mut_refuse`、`opaque_ptr_assign_refuse` 负例；`raw_extern_public_ok` native、`raw_extern_private`、`raw_extern_bare_refuse` 隔离正反例）+ 各自 golden。`check-repository.vel` 新增 ABI 门禁：`llvm_sys` 以外（除 driver 单个 `_exit`）不得有 `unsafe extern c def`；raw 声明必须私有；`llvm_sys.vel` 必须恰有 125 个 LLVM-C 声明（当时门禁；当前为 129）且不含 `vela_*`，`vela_mem.vel` 恰有 7 个 `vela_*` 且不含 LLVM-C；`llvm_sys`/`llvm_shim` 中 `ptr_from_int(`/`ptr_to_int(` 只允许在 `abi_bridge.vel`；`llvm_backend` 不得依赖/导入 `llvm_sys`；`compiler/vela.pkg` 必须含 `pkgs/llvm_sys`、`llvm_shim/vela.pkg` 必须含 `[dependency.llvm_sys]`。
- **验证（本切片 + 合并 main 的联合树实测）**：`tools\build.ps1 -Dev -Quiet` 通过（多次迭代）；正常全量 `tools\build.ps1 -Quiet`：**IR fixpoint 52,067,667 bytes identical**，`package build compiler` 通过；`build\build.exe -TestOnly -UpdateDigests -Quiet` 重录 lex/parse digests 后全量 **487 passed / 0 failed（487 checks，904 captures）**（基线 480/895 + 7 个新用例/9 captures）；`checkrepo` ok（**1,114 tracked files**）；seed 由已验证 stage2 用 `tools\seed.ps1 pack` 重打：**2,593,107 字节**（SHA-256 `280517728EBF6C1EC48AF2D6708A95755557F2FF3C1334F767223CD9B175A173`），解压 `build/vela.exe` **8,009,216 字节**（SHA-256 `2D72623B3B18056F0268934BBA0AF81544985F585CD55E35D13A6167654C959A`），inflate/repack 往返哈希一致。合并的 main 改动含 `VELA_NO_OPT`（dev-only 跳过 O2；见 tools/build.vel 注释）。
- **编译器 IR 证据（本切片当时）**：对本切片编译器自身 `emit-llvm`（52,067,667 字符）中 125 个 `declare ... @LLVM*` 逐一核对：125/125 存在（当前 `llvm_sys` 为 129 个声明），指针参数/返回值位置与 typed 签名完全一致（如 `declare ptr @LLVMContextCreate()`、`declare ptr @LLVMGetDefaultTargetTriple()`、`declare i32 @LLVMGetTargetFromTriple(ptr, ptr, ptr)`、`declare ptr @LLVMCreateTargetMachine(ptr, ptr, ptr, ptr, i32, i32, i32)`、`declare i32 @LLVMTargetMachineEmitToFile(ptr, ptr, ptr, i32, ptr)`）；旧 int 桥下的 `declare i64 @LLVMContextCreate()` 不再出现。
- **剩余/未完成（诚实留白）**：`llvm_shim` 内部句柄表/状态块仍是 int（`abi_bridge.vel` 的 `ptr_from_int`/`ptr_to_int` 桥）；7 个 `vela_mem_*` 仍是 int 地址；driver `_exit` 仍是私有 raw extern；`llvm_sys` 无句柄所有权/生命周期类型（dispose 配对仍是 C 契约，调用方 unsafe）；`size_t`/`uint64_t` 用 `int`、`unsigned`/枚举用 `i32` 在 x64 上正确但无 `usize`/`size_t`/`intptr_t` 平台宽度类型、无 32 位/非 Windows 目标；LLVM-C 枚举/LLVM-C 结构体按值未支持；未引入 C 代码/Cargo/新包格式。`std.sys` 的 47 个 extern 仍是 x64 int 指针（I-07 另一部分）。

## 附：当前基线 `6590f11`（2026-12-30）——safe-refs 第二切片、缓存、size 档与脚本源码减半

上面各附录的验证数字（480/0、487/0、517/0；以及 `c79dbc7` 的 546/0、fixpoint
54,242,435、seed 2,693,851、125 LLVM-C 等）是相应切片当时的历史；当前联合树
（main `6590f11`）的门禁为：**IR fixpoint 54,736,467 bytes identical**（比较
两代默认 O2 IR）；全量 **570 passed / 0 failed（570 checks，1,010 captures，含
`selfhost_fixpoint`；引用用例 11 run + 42 refuse）**，真实全量两次 570/0；
`checkrepo` ok（**1,281 tracked files**）；LLVM-C 为 **129** 个私有 extern/typed
包装（`sh_llvm_c_*` 129 个）；seed `compiler/bootstrap/vela-seed.exe.gz`
**1,767,303 字节**（SHA-256
`DE0CFCD8C6CCA5795E78EEC64481C617B48C74407267211E2D5F3FD21D217D4D`），解压
`build/vela.exe` **4,976,128 字节**（SHA-256
`D2DDA0D37EBD3BACDAA2E45DDFD20D692F87B934FE41CDEC17DB76A2627E57E5`），
inflate/repack 往返哈希一致、稳态重生成可复现。

- **safety-api 第一切片（`7ea5821`）**：只收紧安全边界，未改编译器/工具/seed。
  `std.mem` 8 个裸地址入口与 `std.sys` 对应 8 个 `mem_*` 改为 `unsafe def`；
  `std.bytes` 5 个裸区域入口为 `unsafe def`、`Buffer` 加私有 token 变 move-only；
  `std.sync.Channel` 变为不透明 typed handle（私有 int raw、无安全构造/codec、
  invalid 安全返回错误）；codec/free/unlock/wait/`thread.join`/`net.shutdown`
  为 `unsafe def`；`mutex_lock`/wake/`spawn`/`close_socket` 仍安全。47 个
  `unsafe extern c def` 仍全在 `sys/windows.vel`，业务模块 0 extern。
  unsafe 内部仍无运行期边界/悬垂/double-free/数据竞争检查；RAII/Drop/guard、
  `Mutex<T>`+poisoning、Send/Sync、泛型 `Sender[T]`/`Receiver[T]`、typed thread
  spawn、M:N 仍是 **task-38 未完成**。
- **safe-refs 第一切片（`c79dbc7`）**：语法/类型 `&T`/`&mut T`、`&place`/
  `&mut place`、`*r` 读、`*r = v`/`(*r).f = v`/`(*r)[i] = v` 写；函数参数可
  引用；保守词法借用检查（共享可并存、可变独占、借用期间防写/移动/再借用；
  共享/可变冲突、非 mut 取 `&mut`、通过 `&T` 写、从引用移出、返回引用、引用
  字段/数组/临时借用/闭包捕获/调用实参别名冲突等拒绝）；`&T` Copy、`&mut T`
  move-only；解释器 `interp_ref.vel` + LLVM 双路径一致；5 个 run + 24 个 refuse
  测试（`ref_*`）。
- **safe-refs 第二切片（`de21926`，`fedf774`，task-25 phase 2）**：返回引用
  （函数恰好一个引用参数时的单输入生命周期省略）、`&*r`/`&mut *r` 重借用、
  `*r += v` 复合赋值、通过引用调方法（自动解引用）；`sema/check_ref.vel` 等
  落地，引用测试变为 **11 run + 42 refuse**；全量 **570 checks（1,010
  captures）**，解释器/LLVM 双路径一致。**仍缺**：NLL/最后使用分析、显式
  生命周期参数（`'a`）、多输入引用消歧、引用字段/struct/enum/数组/闭包/全局
  聚合、方法返回引用、引用与 raw pointer/FFI 转换、Send/Sync/async 引用、
  Drop/部分移动、provenance/边界/UB 检测、数组/`str`/`bytes` 切片视图（只有
  `str` 的 `s[a:b]`/`s[a:]`）；借用是根绑定粒度（`&mut s.a` 与 `&s.b` 冲突）。
  安全引用仍保守，**不可宣称比 Rust 安全**；**task-25 仍 in_progress/未完成**。
- **内容哈希构建/测试缓存（`f777fa3` 合入，`tools/build.vel`）**：全部用 Vela
  实现；`build/cache`；64 位 FNV 双哈希内容键，含 `VELA_NO_OPT`/`VELA_STD`/
  `VELA_SELF`/生效的 `VELA_SIZE_OPT` 档等；失败不缓存；`-Filter`/`-UpdateDigests`
  永远真跑；`VELA_NO_CACHE=1` 绕过。热实测（`team/scripts-core` 分支，脚本重构
  后）：`build\build.exe -Quiet` **0.78–1.1s**、热全量测试 **1.0s**；经未改
  PowerShell stage0 `tools\build.ps1 -Quiet` 热全量 **3.3s**（**未达 100×/2.5s**，
  瓶颈=inflate seed 0.46s + 用 seed 重编译 `build.vel` 约 1.5–2s + 缓存命中约
  0.8–1.1s + PS 启动/复制 DLL；未把逻辑塞进 PowerShell）。此前 `92714b4` 的
  0.548–0.611s/0.76s/1.10s 与 2.79–4.13s 约 80–95× 为历史。
- **工具链 size 档（`01d8e3f` 合入 `team/size`，`74d2b61`/`37a996e`；`92714b4`
  把生效的 `VELA_SIZE_OPT` 档计入构建/测试缓存键）**：`VELA_SIZE_OPT=oz|os|off`
  （默认 `oz`）；LLVM 23 无 `-Os`/`-Oz` 管线级别，改为 `default<O2>` + 每函数
  `optsize`/`minsize` + 除 `main` 外 internal linkage + `globaldce` + 两遍
  `iroutliner`；用户程序 `vela build/run` 仍默认 O2，`-Dev` 自编译保持 O2，
  fixpoint 比较两代默认 O2 IR。**未达减半**：compiler.exe/vela.exe
  8,412,672→**4,976,128 B（−40.85%，59.15%）**；seed gz 2,719,827→**1,767,303 B
  （−35.03%，64.97%）**；build.exe 217,600→195,584（−10.1%）；vela-pkg.exe
  586,752→**345,600 B**（−41.1%；脚本减半使 size 档产物由 418,816 进一步降到
  345,600，其余工具二进制不变）；check-repository.exe 180,224→172,544（−4.3%）；
  run_tests.exe 209,408→191,488（−8.6%）；vela-lexer.exe 270,848 未变。
  **二进制未达减半**。size 档全量 570/0（1,010 captures）、fixpoint 54,736,467
  字节一致、seed 稳态重生成可复现、checkrepo ok（1,281 tracked）。代价：完整
  稳态构建约 **428s**（过渡约 498s；原 O2 约 276s；自编译 size 档 262–311s vs
  O2 63–86s，主要花在两遍 `iroutliner`）；`-Dev` 88s。
- **脚本源码减半（`88165cd`/`6590f11`）**：`tools/build.vel` 1,628 行/59,524 B
  → **815 行/30,072 B**（−49.9% 行/−49.5% 字节）、`tests/run_tests.vel`
  994/36,359 B → **406/15,167 B**（−59.2%/−58.3%）、`tools/check-repository.vel`
  524/18,127 B → **254/10,488 B**（−51.5%/−42.1%）、`tools/vela-pkg.vel`
  2,490/89,666 B → **1,242/44,007 B**（−50.1%/−50.9%）；四项合计 5,636 行/
  203,676 B → **2,717 行/99,734 B（保留 48.2% 行/49.0% 字节，均 ≤50%）**。
  **不是代码量减半**：纯代码行 4,744→2,698（−43.1%），注释 572→19、空行
  320→0、缩进压到 2 空格（偏离 4 空格 Vela 风格，已知 tradeoff）；总行数/字节
  达标由代码行 −43.1%、注释大幅精简（572→19）与空行/缩进压缩共同构成。功能/CLI/输出/
  退出码不变；验证（两条分支各自与合并树）：默认 size 档完整构建 fixpoint 54,736,467 字节一致、全量
  570/0（1,010 captures）、checkrepo ok（1,281 tracked）、`vela-pkg` 新旧 exe 对
  `tests/fixtures/pkg` 60/60 例 stdout/stderr/退出码逐字节一致（`pkg_cli` 70 项
  断言）、`build.vel` 多过滤集输出与旧二进制一致、`-Dev`/`VELA_SIZE_OPT=off`
  缓存键 miss/hit 正确、批处理临时文件落在 `build\_*.bat`（不再写仓库根）；自指
  golden 仅更新 `tests/golden/digests.txt` 的 `lex run_tests`/`parse run_tests`
  两行（263654113→332663025、176696448→170784957），其余 60 条摘要不变；缓存/
  `-Shards`/`-UpdateDigests`/size 档行为保持。
- **仍开放**：task-36（`in_progress`：大模块/SCC、共享状态、可见性、内部 int
  桥、std/tools 包化与根 workspace）；task-25 其余（见上）；task-38（RAII/Drop/
  guard、`Mutex<T>`+poisoning、Send/Sync、泛型通道、typed thread spawn、M:N）；
  task-39 剩余（runtime `ll_concat_into` malloc 不释放/arena 回收、其他线性化、
  分配统计/上限/OOM、compiler 内部拼接热点）；task-19 剩余（脚本源码已减半
  `88165cd`/`6590f11`，四项 5,636 行/203,676 B → 2,717 行/99,734 B，保留 48.2%
  行/49.0% 字节；**不是代码量减半**：纯代码行 4,744→2,698 −43.1%，注释 572→19、
  空行 320→0、2 空格缩进；小工具减半受静态 CRT 地板限制；增量模块/前端缓存、
  并行 lowering/构建；100× rustc 未测未达）；task-40 剩余结构空白；task-15
  backlog。硬指标均未达成/未认证。
