# FFI 安全边界：`unsafe` 能力上下文（task-13 切片）

本文记录本次落地的 FFI/unsafe 边界的**真实语义**、检查器在哪一步拒绝什么、编译器自身
如何迁移，以及明确没有做到的事。它不是完整的能力系统：没有 capability 值、没有模块级
声明、没有句柄/生命周期规则；这些仍按 [FEATURE_GAP_MATRIX.zh-CN.md](FEATURE_GAP_MATRIX.zh-CN.md)
和 [LANGUAGE_AUDIT.zh-CN.md](LANGUAGE_AUDIT.zh-CN.md) 的原文计算。

## 当前状态（main `6590f11`，2026-12-30：llvm-abi 第一切片 + safety-api + safe-refs 第一/第二切片 + 缓存 + size 档 + 脚本源码减半）

> 本节原为 `team/llvm-abi` 时的状态段，保留其 typed `llvm_sys` 事实；其后
> safety-api（`7ea5821`）、safe-refs 第一切片（`c79dbc7`）、safe-refs 第二切片
> （`de21926`：返回引用+单输入生命周期省略、`&*r`/`&mut *r` 重借用、`*r += v`、
> 通过引用调方法）、内容哈希构建/测试缓存（`f777fa3`）、size 档（`01d8e3f`，
> `92714b4` 把生效的 `VELA_SIZE_OPT` 档计入缓存键）与脚本源码减半
> （`88165cd` 合并 `team/scripts-core`、`6590f11` 合并 `team/scripts-pkg`；四项
> 5,636 行/203,676 B → 2,717 行/99,734 B，48.2% 行/49.0% 字节；非代码量减半：
> 纯代码行 4,744→2,698 −43.1%，注释 572→19、空行 320→0、2 空格缩进）已合入；
> std 侧与内存模型的
> 当前表述已并入本节（“safety-api / safe-refs 之后”与“能力边界”）及文末
> Task 指向；完整事实以 ROADMAP 第 0 节为准。LLVM-C 为 **129** 个私有 extern
> 与 129 个 typed 包装（llvm-abi 时 125；size 档新增 `LLVMGetFirstFunction`/
> `LLVMGetNextFunction`/`LLVMCountBasicBlocks`/`LLVMGetValueName2`）。

- **编译器侧（typed LLVM-C ABI 已落地第一切片）**：LLVM-C 桥拆成两个包：
  - `compiler/pkgs/llvm_sys`（新包，零依赖）：`src/llvm_sys.vel` 定义 **12 个
    opaque 句柄类型**（`LLVMContext`、`LLVMModule`、`LLVMType`、`LLVMValue`、
    `LLVMBasicBlock`、`LLVMBuilder`、`LLVMTarget`、`LLVMTargetMachine`、
    `LLVMTargetData`、`LLVMAttribute`、`LLVMPassBuilderOptions`、`LLVMError`）+
    **129 个私有 `unsafe extern c def`**（按 LLVM 23.1.1 头文件逐项核对；旧文档
    的 130/123 计数有误；llvm-abi 时 125，size 档新增 4 个后为 129）+ 129 个 typed `pub unsafe def llvm_c_*` 包装。句柄/
    指针/字符串/out 参数全部 typed：`LLVMContextRef` -> `*mut LLVMContext`，
    `const char*` -> `*const u8`，`char*` -> `*mut u8`，`T**` -> `*mut *mut T`；
    标量按 C 宽度（`unsigned`/C 枚举/`LLVMBool` -> `i32`，`size_t`/`uint64_t`/
    `unsigned long long` -> `int`（x64），`double` -> `float`）。7 个 `vela_*`
    原始内存 helper 不与 LLVM-C 混放：在 `src/vela_mem.vel`（`vela_mem_*`，仍是
    int 地址）。
  - `compiler/pkgs/llvm_shim`（依赖 `llvm_sys`）：`abi_bridge.vel` 是内部 int
    句柄/状态块与 typed 句柄之间的**唯一**转换层（`sh_llvm_c_*` 129 个一调用
    转发 + `sh_out_int`；`ptr_from_int`/`ptr_to_int` 只在这里）；`llvm_shim.vel`
    + `shim_helpers.vel` 是 92 个 `unsafe def vshim_*`（87 个 `pub`）。内部句柄表
    仍是 `int`（`sh` 状态块、`(module id << 32) | slot`），**没有**声称内部
    handle 已 typed。
  - `llvm_backend` 不直接依赖/导入 `llvm_sys`（DAG：
    `llvm_backend -> llvm_shim -> llvm_sys`）；`llvm_shim`/`llvm_backend`/其它包
    不再有 `unsafe extern c def`；driver 另有 1 个 `_exit` extern（非 `pub`）。
  - 多文件程序里 `unsafe extern c def` 现在按模块作用域处理（`name$<file>`），
    后端在发符号名时擦除后缀恢复 C 名；非 `pub` raw 声明不能被其它模块 import
    或裸名调用，模块只能通过 `pub` Vela 包装暴露 C。加载器对 `from M import`
    报 `cannot import private function ...`，裸名引用报 `undeclared name`。
  - 仍保留的 int 桥/未完成：`llvm_shim` 内部 int 句柄表与 `sh`/module 句柄字、
    `abi_bridge.vel` 的转换、7 个 `vela_mem_*`（int 地址）、`std.sys` 的 47 个
    extern、driver `_exit`；I-06 的"内部 handle 全面 typed / 所有权类型系统化 /
    disposable 配对类型"与 I-07 的"彻底删除 x64 int 指针桥、`usize`/`size_t` 等
    平台宽度类型、32 位/跨平台 ABI"未完成。
- **std 侧**：47 个 `unsafe extern c def` 全部集中在 `library/std/src/sys/windows.vel`
  （mem 15、net 18、sync 9、thread 3、fs 2）；`sys/mod.vel` 是 typed PAL
  门面；业务模块 0 extern。`std.sys` 仍是 std 模块、Windows-only、不是独立
  `vela.pkg` 包。**safety-api / safe-refs 之后**：`std.mem` 的
  `block/release/load_i64/store_i64/load_byte/store_byte/copy/fill` 与对应 8 个
  `std.sys.mem_*` 是 `unsafe def`；`std.bytes` 的 `text_at/store_text/load_u8/
  store_u8/append_bytes` 是 `unsafe def`，`Buffer` 加私有 token 变 move-only；
  `std.sync` 的 `Channel` 是不透明 typed handle（私有 int raw、无安全构造/codec、
  invalid 安全返回错误），`channel_to_word/from_word`、mutex/condvar codec、
  `channel_free/mutex_free/condvar_free`、`mutex_unlock`、`condvar_wait`、
  `thread.join`、`net.shutdown` 为 `unsafe def`，`mutex_lock`/wake/`spawn`/
  `close_socket` 仍安全。unsafe 内部仍无运行期边界/悬垂/double-free/数据竞争
  检查；`Mutex`/`Condvar`/`Channel`/`Thread` 仍无 RAII/Drop/guard、`Mutex<T>`+
  poisoning、Send/Sync、泛型通道、typed thread spawn、M:N（task-38 未完成）。
- **能力边界**：仍只是词法 `unsafe` 上下文 + 人工契约；无 capability 值/句柄
  生命周期/模块级策略/unsafe 方法；完整内存/安全引用模型由 task-25 承担
  （**in_progress，第一、第二切片已合入 `c79dbc7`/`de21926` 但远未完整**）：已有
  `&T`/`&mut T`、`&place`/`&mut place`、`*r` 读/写、函数参数引用、保守词法借用
  检查、`&T` Copy/`&mut T` move-only、解释器 `interp_ref.vel` + LLVM 双路径、
  返回引用+单输入生命周期省略、`&*r`/`&mut *r` 重借用、`*r += v`、通过引用调
  方法，11 run + 42 refuse；typed raw pointers 已全 pointee（ptr-model）但无
  provenance，越界/悬垂/双重释放仍是未检测 UB；仍缺 NLL/显式生命周期参数
  （`'a`）、多输入引用消歧、引用字段/struct/enum/数组/闭包/全局聚合、方法返回
  引用、引用与 raw pointer/FFI 转换、Send/Sync/async 引用、`Drop`/部分移动、
  provenance/边界/UB 检测、数组/`str`/`bytes` 切片视图（只有 `str` 的
  `s[a:b]`/`s[a:]`）；借用是根绑定粒度（`&mut s.a` 与 `&s.b` 冲突）。安全引用
  仍保守，**不可宣称比 Rust 安全**。task-25/38 完成前不得声称内存安全或生产成熟。

## 0. 一句话

- `extern c` 声明只有一种写法：**`unsafe extern c def ...`**。裸 `extern c def` 被
  parser 拒绝，并直接给出改写的句子。
- 调用一个 `extern c` 函数，或调用一个 `unsafe def` 函数（由 Vela 写的危险函数），
  只允许出现在 **unsafe 上下文**里：`unsafe def` 的整个函数体，或函数体里的语句
  `unsafe { ... }`。其他位置是 checker 的 **safety error**，带调用行的行号。
- `extern c` 函数与 `unsafe def` 函数**不是值**：取函数值（把它绑定到函数类型、传出去）
  也被拒绝。边界唯一的入口是写在 unsafe 上下文里的一次直接调用。否则
  `f: (i32) -> i32 = abs` 会把能力洗成普通函数值，调用点就再也看不见它。
- 普通代码（safe 函数、普通语句）只能调用 safe 函数；标准库和编译器**自己**已经迁移：
  迁移时 `library/std/src/{mem,thread,sync,net,fs}` 共 47 个 extern 声明是
  `unsafe extern c def`（mem 15、net 18、sync 9、thread 3、fs 2），初始迁移的公开
  包装函数是 safe 的（`unsafe { ... }` 留在内部）；**task-37 之后**这 47 个声明已
  全部集中到 `library/std/src/sys/windows.vel`，业务模块 0 extern，经 `std.sys`
  门面调用（见 `docs/FFI_SYS_BOUNDARY.zh-CN.md`）。**safety-api（`7ea5821`）之后**，
  裸地址/可伪造句柄入口不再是 safe 包装：`std.mem` 的 `block/release/load_i64/
  store_i64/load_byte/store_byte/copy/fill` 与对应 8 个 `std.sys.mem_*`、`std.bytes`
  的 `text_at/store_text/load_u8/store_u8/append_bytes` 是 `unsafe def`；`Buffer`
  变 move-only；`std.sync.Channel` 是不透明 typed handle；`channel_to_word/from_word`、
  mutex/condvar codec、`channel_free/mutex_free/condvar_free`、`mutex_unlock`、
  `condvar_wait`、`thread.join`、`net.shutdown` 为 `unsafe def`；`mutex_lock`/wake/
  `spawn`/`close_socket` 仍安全。业务模块因此可以含 `unsafe` 块（在受限入口内），
  但 extern 仍只在 `sys/windows.vel`。
  编译器自己的 LLVM-C 桥现在是两个包 `compiler/pkgs/llvm_sys`（typed ABI）与
  `compiler/pkgs/llvm_shim`（Vela 适配层）：`llvm_sys/src/llvm_sys.vel` 集中
  **129 个私有 `unsafe extern c def`**（LLVM 23.1.1 头文件逐项核对；旧文档
  130/123 有误；llvm-abi 时 125，size 档新增 4 个后为 129）+ 12 个 opaque 句柄类型 + 129 个 typed `pub unsafe def
  llvm_c_*` 包装，指针/句柄/C 字符串/out 参数全部 typed（`*mut T`/`*const T`/
  `*const u8`/`*mut u8`/`*mut *mut T`），不再以 `int` 声明 C 指针；
  `llvm_sys/src/vela_mem.vel` 单独放 7 个 `vela_*` 原始内存 helper（非 LLVM-C，
  仍是 int 地址）。`llvm_shim.vel`（1,7xx 行）与 `shim_helpers.vel`（1,6xx 行）
  是 92 个 `unsafe def vshim_*`（87 个 `pub`）、句柄表、校验和错误消息，全是
  Vela；`abi_bridge.vel` 是 shim 内部 int 句柄到 typed 句柄的唯一转换层
  （`ptr_from_int`/`ptr_to_int` 集中在此）。`llvm_backend` 包各模块对 87 个
  `vshim_*` 的调用（1,433 次引用）仍在 unsafe 块里，所以边界规则没有放宽；
  driver 另有 `_exit` 1 个私有 extern；`llvm_backend` 不依赖/不导入
  `llvm_sys`。多文件程序中非 `pub` 的 raw extern 声明按模块私有
  （`name$<file>`；后端发符号时擦除后缀），不能被其它模块 import 或裸名调用。
  这不是“FFI 已成熟”：平台仍只有 Windows，能力仍是词法 `unsafe` 加人工契约，
  `std.sys` 是 std 模块而非独立 `vela.pkg` 包；`llvm_shim` 内部 int 句柄表/状态
  块、`abi_bridge.vel` 的 int 桥、7 个 `vela_mem_*` 与 `std.sys` 的 x64 int
  指针 ABI 仍是 FFI 债（I-06/I-07 未完成）。
- 规则是**静态**的、只有语法上的上下文：写不出 unsafe 上下文，就调用不到外部函数。

## 1. 表面语法

```
unsafe extern c def abs(x: i32) -> i32      # C 声明（唯一写法）

unsafe def risky(x: int) -> int { ... }      # unsafe 函数：函数体是 unsafe 上下文，
                                             # 调用它也需要 unsafe 上下文

def wrapper(x: int) -> int {                 # safe 函数
    unsafe {                                 # unsafe 块：语句，不是表达式
        return risky(x)
    }
}
```

- `unsafe` 是关键字（lexer 的 keyword id **30**，此前 1–29 被 `extern`…`lambda` 占用）。
  检查过全树：没有任何 `.vel` 用 `unsafe` 作标识符（只有 llvm_backend 的一个局部变量
  `unsafe`，已改名 `unsafed`）。
- `unsafe def f` 在 def 节点的 word 6 上置 **flag 256**（`FLAG_UNSAFE`，generic 64、
  trait 签名 128 之后的下一位）。`unsafe extern c def` 同时带 extern bit 8；外部函数
  仍由 `FT_BODY < 0` 认定，与之前一致。
- `unsafe { ... }` 是新的语句节点 **kind 62**：word 1 = 第一条语句，word 2 = 语句数
  （与 `if` 的 then 体 2/3 同样的两格）。`unsafe` 只允许三种后继：`def`、
  `extern c def`、`{`；别的都报语法错误。
- `unsafe { ... }` 必须写在函数体里（`cx.fndef == 0` 时拒绝）。语义上它就是一个普通
  语句块：语句原地执行、内部声明的作用域就是它自己，里面的 `return`/`break`/`continue`
  照常离开外层函数/循环。它多加的只是 checker 的 unsafe 上下文。
- 方法形状的 `unsafe def`（struct 体里的 `unsafe def m(self: S)`）被 parser 拒绝：
  方法调用 `p.m()` 走 receiver 的方法表而不是 `SYM_FUNC` 直接调用，本切片的方法路径
  不携带能力检查；在它能携带之前，拒绝比留洞诚实。

## 2. 检查器的规则

检查器新增一个状态：`VM.unsd`（unsafe depth，追加在 VM 结构尾部；`vm_new` 的位置
构造器多一个 0）。普通代码是 0；`ck_function` 在对函数体做 walk 之前把它设成 1
（当且仅当该 def 的 flag 256 置位），`ck_stmt` 的 kind-62 分支把它 +1 并在返回时恢复。
`ck_function` 结束、`ck_stmt` 的块结束都会恢复旧值：

- 函数体从**声明**开始：`unsafe def` 的 body 全程是 1；safe 函数的 body 从 0 开始
  （即使它是在某个 unsafe 块里被调用 —— 调用的上下文不会漏进被调函数）。
- lambda 有自己的函数记录：在 `unsafe { ... }` 里写 `lambda (...) -> ... { 调用 extern }`
  body 仍从 0 开始，需要自己的 `unsafe { ... }`。测试 `unsafe_lambda_body` 固定这一点。
- 嵌套的 unsafe 块是深度，不是布尔：unsafe def 里再写 unsafe 块也合法，出来恢复。

规则在 `ck_expr` 的 call（kind 26）分支里、`ck_extern_call` 之后由 `ck_unsafe_call`
执行：callee 是名字（`SYM_FUNC`）时取函数记录 f：

1. `FT_BODY(f) < 0` → extern c 函数：`vm.unsd == 0` 时
   `ck_safety(... "'abs' is an `extern c` function: calling it requires an `unsafe`
   context -- wrap the call in `unsafe { ... }` or declare the enclosing function
   `unsafe def ...`")`；
2. 否则若 def 的 flag 256 置位 → unsafe def：同样在没有 unsafe 上下文时拒绝，
   句子是 `'risky' is an `unsafe def` function: calling it requires an `unsafe` context ...`。

`ck_expr` 处理名字表达式（kind 25）时，`SYM_FUNC` 的函数名如果出现在**值**位置
（直接调用的 callee 不走这里），同样拒绝：

- extern c 函数：`'abs' is an `extern c` function: it is not a value -- call it directly
  from an `unsafe { ... }` block`；
- unsafe def：`'risky' is an `unsafe def` function: it is not a value -- an unsafe function
  may only be called directly, inside an `unsafe` context`。

这两条把“函数值”这个洗能力的出口也堵上：本切片里没有任何办法把一个 extern/unsafe
函数变成可被 safe 代码调用的值。

parser 端另外两条：裸 `extern c def` → `syntax error: an `extern c` declaration is an
unsafe boundary: write `unsafe extern c def ...``；struct 体里的 `unsafe def` →
`syntax error: a method cannot be an `unsafe def`: write a top-level `unsafe def` and
pass the value as a parameter`。

**没有改的既有规则**：extern c 参数/返回的类型限制（标量 + `str` 参数、标量返回）、
调用实参的逐参数类型检查（`ck_extern_arg`）、重复声明的原型一致性、extern c 方法
声明被拒，都是上一轮已有的检查，原样保留；`ck_unsafe_call` 排在它们之后，所以
一个已经因参数类型被拒的调用仍然报原来那条更具体的诊断（既有的 refuse 测试
golden 不变）。

## 3. 编译器与标准库的迁移

- `compiler/pkgs/llvm_sys/src/llvm_sys.vel`：129 个 LLVM-C 私有 `unsafe extern c def`（llvm-abi 时 125；size 档新增 `LLVMGetFirstFunction`/`LLVMGetNextFunction`/`LLVMCountBasicBlocks`/`LLVMGetValueName2`），句柄/指针/字符串/out 参数全部 typed（`*mut T`/`*const T`/`*const u8`/`*mut u8`/`*mut *mut T`），每个配一个 typed `pub unsafe def llvm_c_*` 薄包装；`vela_mem.vel` 单独放 7 个 `vela_*` 原始内存 helper（`vela_mem_*` 包装，非 LLVM-C，仍是 int 地址）。`llvm_shim` 依赖 `llvm_sys`：`abi_bridge.vel` 是内部 int 句柄 ↔ typed 句柄的唯一转换层（`sh_llvm_c_*` + `sh_out_int`），`llvm_shim.vel` + `shim_helpers.vel` 是 92 个 `unsafe def vshim_*`（87 个 `pub`）；driver 另有 `_exit` 1 个私有 extern。`llvm_shim`/`llvm_backend`/其它包 0 个 raw extern。
- `llvm_backend` 包（拆分后 10 个模块）：调用 `vshim_*` 的函数都在 `unsafe { ... }` 块里（原先是 130 个顶层函数整体包进 `unsafe`；合并 main 的 async、字符串等之后）。
- `library/std/src/mem/mod.vel`（15 个声明）、`thread`（3）、
  `sync`（9）、`net`（18）、`fs`（2），共 47 个：迁移为 `unsafe extern c def`
  后（公开包装函数内部把 extern 调用放进 `unsafe { ... }`）。**task-37 之后**
  这 47 个声明已全部集中到 `library/std/src/sys/windows.vel`，业务模块经
  `std.sys` 门面调用，0 extern；**safety-api 之后**裸地址/可伪造句柄/误用 free
  等入口改为 `unsafe def` 或私有字段拒绝，业务模块不再宣称“无 unsafe”，但
  extern 仍只在 `sys/windows.vel`；`net`/`sync`/`thread` 的经 `*_to_word`/
  `*_from_word` 跨越 trampoline 的 typed handle（codec 现为 `unsafe def`）见
  `docs/FFI_SYS_BOUNDARY.zh-CN.md`。
- `run_command` 等 runtime **builtin 不在边界内**：它们是语言自己的操作（`read_text`、
  `env`、`now` 一样），不是 extern c 能力；`std.io.shell` 仍是 safe 包装。
  把 `run_command` 一起纳入 unsafe 会让编译器自己的 `driver.vel` 必须写 `unsafe`，
  而引导种子（见下一节）读不懂新语法 —— 这一项留给后续切片的 bootstrap 方案。
- 没有 C runtime/LLVM shim 的代码改动：边界完全是前端（parser + checker）的规则，
  两个执行器对 `unsafe` 语法都不需要特判（见下）。

## 4. 两个执行器

`unsafe` 是 checker 的上下文，不是运行时概念：

- 解释器：`exec_stmt` 的 kind 62 分支 `return run_body(..., word 1)`；`dbg_walk_body`
  也走进它的语句表（调试器的 vars 看到块里声明的局部）。
- LLVM：`ll_reserve_stmt` 对 kind 62 预留块内声明的槽（`ll_reserve_body` word 1）、
  `ll_stmt` 对 kind 62 发 `ll_body(... word 1)`；`return`/`break`/`continue` 由这两种
  已有的发射自然离开外层。
- `dump` 打印 `unsafe` 头和语句体；`generics.vel` 的克隆/返回修补/单态化三个 walker
  都加 kind 62（`unsafe { ... }` 里的语句 clone 成新节点）；
- parser 的 `defers_stamp` 走进 kind 62（块里的 `return` 要拿到函数的 defer 链；
  `unsafe_block_ok` 的 `with_defer` 固定这一点）。
- `ck_body_has_defer`、`ck_has_break`、`ck_always_returns` 三个 checker 小 walker
  与 ownership 的 `ck_own_stmt` 都加 kind 62：unsafe 块里写的 `defer`/`break`/`return`
  和没有块的写法一样算数，unsafe 块里的 move 也按顺序被 ownership 看到。
- 因此 `unsafe_block_ok` / `unsafe_def_ok` 是 `run` 模式（解释器与编译都跑），
  而 `unsafe_ffi_ok` 是 `native`（解释器不能调 C）。

## 5. 自举：原生种子与两阶段过渡

main `81ef816` 已经把引导从“生成的 C 编译器种子”换成**原生二进制种子**
`compiler/bootstrap/vela-seed.exe.gz`（本仓库 LLVM 后端口从 Vela 编译器源码编出的
可执行文件）。`tools/build.ps1` 的流程是：inflate 种子到 `build/vela.exe` →
用 seed 编 `tools/vela-pkg.vel` → `vela check compiler`（workspace 9 包，带
`--pkg-context`、`--locked`）→ seed 自编译 `driver/src/main.vel` → 比较两代对同一
包入口发出的 LLVM IR（fixpoint）→ 把 stage2 提升为 `build/vela.exe` → 用晋升后
的编译器做 `vela-pkg build compiler`（`--out` 包构建冒烟）；`-RegenerateSeed` 把这份已验证的 stage2 重新打包为
下一个种子。task-13 的分两步提交（`ffc47e9` stage A / `035a9e2` stage B）是在旧的
C 种子（old-emitter + `compiler/bootstrap/vela.c`）下做的；合并 main 之后 `vela.c`
按 main 的删除作废，引导改为下面的原生种子过渡：

1. **过渡源 S_A**（临时，不提交）：合并后的源码，但把 unsafe 的强制关掉、文法回到
   旧写法 —— parser 接受裸 `extern c def`，checker 不挂 `ck_unsafe_call`/函数值拒绝，
   `llvm_shim.vel` 仍是 `extern c def`，`llvm_backend.vel` 不包 unsafe 块（只保留
   变量改名与 kind 62 两处臂）。用 main 的种子（`81ef816` 的
   `vela-seed.exe.gz`）编译它：`tools/build.ps1` 走完 seed → stage2 → fixpoint，
   **fixpoint 43,678,671 字节一致**；`build/vela.exe` 得到的 stage2_A 是“会读
   `unsafe` 语法、但还不强制”的编译器。把它 gzip 成过渡种子（2,260,509 字节）。
2. **真正的合并源码 S_B**（提交树）：stage B 的 unsafe 写法 + 强制。用过渡种子编译：
   seed（stage2_A）能读 `unsafe`（它来自 S_A 的 parser）→ check/self-compile 通过 →
   stage2_B 是由 S_B 编出的**带强制**的编译器；两代对 S_B 的 LLVM IR 逐字节一致
   （**fixpoint 43,696,671 字节**），`-RegenerateSeed` 把 stage2_B 打包为最终
   `compiler/bootstrap/vela-seed.exe.gz`（2,261,398 字节）。随后再用这个最终种子
   构建一遍：fixpoint 仍是 43,696,671 字节一致（见 `build/build-report*.txt`）。

提交里只有最终种子（`vela-seed.exe.gz`）；过渡种子只在本地临时使用。原来的
`compiler/bootstrap/vela.c` 随 main 的删除而删除（它是旧 C 种子，已不在树上）。

## 6. 测试（新增 10 个）

- `run`（解释器 + LLVM）：`tests/cases/core/unsafe_block_ok.vel`（块作用域、块内
  `return`/`break`/`continue`/`defer`、嵌套块）、`unsafe_def_ok.vel`（unsafe def 调
  unsafe def、unsafe def 调 safe 函数、safe 调 safe）。
- `native`：`tests/cases/core/unsafe_ffi_ok.vel`（unsafe 块里调 extern、unsafe def
  里调 extern、safe 包装函数里的 unsafe 块调 extern；`abs`/`strlen`）。
- `refuse`（与 golden `.err` 逐字比对）：
  `unsafe_extern_call_outside`、`unsafe_def_call_outside`、`unsafe_extern_value`、
  `unsafe_def_value`、`unsafe_old_extern_decl`（parser）、`unsafe_def_method`（parser）、
  `unsafe_lambda_body`（lambda 自己的函数记录从 0 开始）。
- 既有 `extern_*` 测试（19 个）按 stage A 已迁移到 `unsafe extern c def` + unsafe 块；
  `extern_c_probe_interp` 的 golden 行号 18→19 更新；digests 重新记录。
- 完整套件在 stage B 树上重跑（见提交报告/最终答复），并含 `selfhost_fixpoint`。

## 7. 没有做 / 明确缺口

- **不是能力系统**：没有 capability 值/句柄/线性类型、没有“只有某些模块拿到能力”的
  策略、没有模块级 unsafe 声明；unsafe 只是“在哪段代码里”的语法上下文。
- **不是内存安全证明**：边界只控制“能不能调 extern c / unsafe def”；`unsafe` 里面
  写错原型、错指针、错长度仍是作者的责任；`std.mem` 的 `block`/`load_i64` 等在
  safety-api 之后虽是 `unsafe def`（安全代码不能调用），但仍是裸地址操作，unsafe
  内部无边界/provenance/double-free 检查，不在任何安全性声称之内。
- 方法形状的 `unsafe def` 不支持（parser 拒绝）；extern c 方法仍被既有规则拒绝。
- lambda 需要自己的 unsafe 块（不继承外层块的上下文）——一致但严格；没有 unsafe
  lambda 语法。
- 没有把 `run_command`（shell）纳入边界（见第 3 节的自举原因）。
- 没有 ABI 层面的新检查（结构体/句柄/长度传参、回调）；`extern c` 仍只接受
  标量、typed raw pointer（`*const T`/`*mut T`）与 `str` 参数、标量/指针/`None`
  返回，没有结构体按值、变参或回调。
- 没有 `unsafe` 与 async/`?`/defer 组合的专门测试（defer 的 `return` 在块里被测了；
  `?` 在 unsafe 块里应当按类型规则工作，未单独测）。
- **Task 指向（当前状态，main `6590f11`）**：typed `llvm_sys` 第一切片已落
  （129 个 LLVM-C extern 全部 typed、独立包、模块私有 extern、C 原型命名/符号
  恢复；llvm-abi 时 125，size 档新增 4 个）；剩余 FFI/OS 边界由 task-36 继续
  （`llvm_shim` 内部 int 句柄表/状态块、`abi_bridge.vel`、7 个 `vela_mem_*`
  int 地址、`std.sys` 47 个 extern 的 x64 int 指针 ABI、`size_t` 等平台宽度、
  所有权/生命周期句柄类型、32 位/非 Windows；I-06/I-07 完整项未完成）。完整
  内存/安全引用模型由 task-25 承担（**in_progress，第一、第二切片已合入
  `c79dbc7`/`de21926` 但远未完整**）：已有 `&T`/`&mut T`、`&place`/`&mut place`、
  `*r` 读/写、函数参数引用、保守词法借用检查、`&T` Copy/`&mut T` move-only、
  解释器 `interp_ref.vel` + LLVM 双路径、返回引用+单输入生命周期省略、`&*r`/
  `&mut *r` 重借用、`*r += v`、通过引用调方法，11 run + 42 refuse；typed raw
  pointers 已全 pointee（ptr-model）但无 provenance/边界检测；仍缺 NLL/显式
  生命周期参数（`'a`）、多输入引用消歧、引用字段/struct/enum/数组/闭包/全局
  聚合、方法返回引用、引用与 raw pointer/FFI 转换、Send/Sync/async 引用、
  `Drop`/部分移动、provenance/边界/UB 检测、数组/`str`/`bytes` 切片视图（只有
  `str` 的 `s[a:b]`/`s[a:]`）。`std.mem` 裸地址 API 已改 `unsafe def`（safety-api），
  但仍是 unsafe 边界而非安全抽象。`std.sync`/`std.thread` 的 Copy typed handle、
  `Mutex<T>`/poisoning、Send/Sync、泛型通道、typed thread spawn、M:N 由 task-38
  重做（safety-api 只把 codec/free/unlock/wait/join/shutdown 改为 `unsafe def`、
  `Channel` 改为不透明 typed handle）。安全引用仍保守，**不可宣称比 Rust 安全**。
  完整语言设计基线已由 task-40 产出（`7a21b21`：11 域 241 条机制、19 个提案）；
  宏/注解/cfg/const eval/`import *`/re-export/`pub(crate)`/模块接口/完整 trait/
  切片等仍未实现。`base64` 等 encoding/str/path 线性化已在 task-39 第一切片
  （`2581dd1`）落地，runtime `ll_concat_into` malloc 不释放/arena 回收等仍开放。
  task-25/38 完成前不得声称内存安全、比 Rust 安全或生产成熟。
