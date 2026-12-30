# Vela 路线图与测量目标

Vela 是一门新语言，不对 0.1 原型承担兼容义务。它应当**像 Python 一样简单易用**，
同时在原生性能、并发、安全与编译速度上具备竞争力。本路线图取代历史计划和会话
记录，严格区分实测基线、已完成里程碑、下一步工作与目标；未完成的事项不写成已完成。

## 0. 当前状态与实测基线（main `2d84e00`，2026-12-29）

`2d84e00` 已合并：

- **P0 完全自举收口**（task-32、task-33）与 **P1 Rust 风格项目/包目录结构**
  （task-34）；task-35 完成了对应文档。
- **task-37 stdlib sys/PAL 收口**（`765ebc9`）：`library/std/src` 的 **47 个
  `unsafe extern c def`** 全部集中到 `sys/windows.vel`，`net`/`mem`/`sync`/
  `thread`/`fs` 业务模块 0 extern、无 unsafe；`std.sys` 是安全 typed 门面，
  但仍是 std 模块、Windows-only，不是独立 `vela.pkg` 包。
- **task-36 Phase 1–3b**（Phase 1/2/3a 于 `592cf6a`；Phase 3b 的
  checker/interpreter/parser/llvm_shim 拆模块、import/pub 精度收口、dbg 查找
  修复、检查器类型一致性修复与 vela-pkg 数组缓冲 128→512 已并入 `2d84e00`）：
  编译器从 13 个扁平拼接文件变为 `compiler/vela.pkg` 的 **8 包 workspace**
  （`core`、`lexer`、`syntax`、`sema`、`interp`、`llvm_shim`、`llvm_backend`、
  `driver`；**38 个模块**、真实 file=module/import/pub），`tools/link-compiler.vel`
  已删除。（`team/llvm-abi` 切片之后是 9 包 40 库模块：新增 `llvm_sys` 包，
  见第 0 节当前状态。）检查器修复使 typed handle 不再被 `int` 冒充、async 调用返回
  `Future`、`*mut T → *const T` 参数可接受、extern 诊断保留；新增负向测试
  `call_arg_int_for_handle`、`handle_value_to_int`。

**task-36 仍为 in_progress，不得写成完成。** 剩余：`interp_exec`（2,202 行）、
`lower_expr`（2,163）、`generics`（2,125）、`parse_grammar`（2,072）、
`resolver`（2,022）五个 >2,000 行模块（checkrepo 过渡额度：`lower_expr`/
`interp_exec` 2,300、`parse_grammar`/`generics` 2,200、`resolver` 2,100）；
其中三个强连通簇需先重构调用形状；共享 VM/表/全局状态重；import/pub 仍是
词法级近似；`VM`/`Ctx`/`LG` 字段全 `pub`，无 `pub(package)`；编译器
`llvm_shim` 仍是 x64 `int` 指针 ABI（typed `llvm-sys` 未做）；无增量/并行
编译；std/tools 包化与根 workspace 未做。

`2d84e00` 实测事实：

| 事实 | 值 |
|---|---|
| C/C++ 跟踪文件 | **0**；`runtime/` 已删除；C 运行时导出 **0**；ignored 0；`vela-team-arch` worktree/branch 已删 |
| LLVM-C 桥 | 两个包：`compiler/pkgs/llvm_sys`（新，零依赖）——12 个 opaque 句柄类型 + **125 个私有 `unsafe extern c def`**（LLVM 23.1.1 头文件逐项核对；旧 130/123 计数有误）+ 125 个 typed `pub unsafe def llvm_c_*` 包装，句柄/指针/C 字符串/out 参数全部 typed（`*mut T`/`*const T`/`*const u8`/`*mut u8`/`*mut *mut T`）；7 个 `vela_*` 原始内存 helper 隔到 `vela_mem.vel`；`compiler/pkgs/llvm_shim`（依赖 `llvm_sys`）：`llvm_shim.vel` + `shim_helpers.vel` 是 92 个 `unsafe def vshim_*`（87 个 `pub`），`abi_bridge.vel` 是内部 int 句柄 ↔ typed 句柄的唯一转换层（`ptr_from_int`/`ptr_to_int` 集中于此）；driver `_exit` 1 个私有 extern；`llvm_shim`/`llvm_backend` 0 个 raw extern，`llvm_backend` 不依赖 `llvm_sys`。**剩余 FFI 债**：`llvm_shim` 内部 int 句柄表/状态块、`abi_bridge.vel`、7 个 `vela_mem_*`、`std.sys` 的 47 个 extern 仍是 x64 int 指针 ABI（I-06/I-07 完整项未完成） |
| 编译器结构 | `compiler/vela.pkg` workspace：**9 包、40 个库模块**（42 个 `.vel` 含 2 个 bin；约 45.5k 行）；真实 file=module、默认私有 + 显式 `pub`、`from ... import ...`；包级 DAG 无环（`core`/`lexer`/`llvm_sys` 为叶子，`llvm_backend` 只依赖 `core`+`llvm_shim`，`llvm_shim` 依赖 `llvm_sys`，仅 `driver` 依赖全部阶段）；`compiler/vela.lock` 已提交（9 包）；`tools/link-compiler.vel` 与 `build/compiler.vel` 已删除；import/pub 仍由标识符出现生成（过宽）；非 `pub` 的 `unsafe extern c def` 在多文件程序中按模块私有（`name$<file>`，后端发符号时擦除后缀） |
| 构建/测试/检查工具 | Vela：`tools/build.vel` 668 行、`tools/check-repository.vel` 438 行（含模块行数棘轮）、`tests/run_tests.vel` 932 行、`tools/vela-pkg.vel` 2,490 行 |
| 剩余 PowerShell | 4 个必需脚本加 1 个可选下载器：`tools/build.ps1` 52 行（stage0 启动器）、`tools/seed.ps1` 38 行（gzip 编解码）、`tests/run.ps1` 26 行、`tools/check-repository.ps1` 37 行；可选 `tools/fetch-llvm.ps1` 193 行 |
| 工具链边界 | 构建/链接路径没有 `cl.exe`/`vcvars`；MSVC/UCRT 库目录（`libcmt.lib` 等）仍是链接输入；`benches/run_bench.vel` 仍自带 `find_vcvars`（不在构建路径） |
| 外部 ABI | LLVM 23.1.1（`LLVM-C.dll`、`LLVM-C.lib`、`lld-link`、头文件）与 Windows x64 ABI 仍是外部依赖；`library/std/src` 的 **47 个 `unsafe extern c def`**（mem 15、net 18、sync 9、thread 3、fs 2）全部在 `sys/windows.vel`；`std.sys` 是安全 typed PAL 门面（仍是 std 模块，不是独立 `vela.pkg`，Windows-only，能力仍是词法 `unsafe` + 人工契约）；`std.mem` 仍是 raw-address 底层；`std.sync` 的 channel 仍是 `int` 堆 token，`Mutex`/`Condvar` 是 Copy typed handle 且公开 `to_word`/`from_word`（不安全，task-38）；`std.thread` 仍只有 `(int) -> None` 单字入口、typed handle 无法跨线程（task-38） |
| IR 不动点 | **52,067,667 bytes identical**（合并 main 后的 `team/llvm-abi` 全量构建实测；旧 51,378,068 是 2d84e00 的数字） |
| 完整测试 | **462 passed / 0 failed**（462 checks，870 captures，含 `selfhost_fixpoint`） |
| Seed | `compiler/bootstrap/vela-seed.exe.gz`：**2,564,457 字节**，SHA-256 `397823F3CD84DCCE877DAA82BAEA6C0D1F34AA5D64D08DB85CBCDF3BD72AE502`；解压 `build/vela.exe`：**7,933,440 字节**，SHA-256 `CF9F1F5C95154726B78658EAEB11BF7018CF95FD8D5F508873B7563A2FEB27ED`；由已验证 stage2 经 canonical codec 重打包，inflate 往返哈希一致、二次 pack 字节一致；唯一 tracked 二进制，仍是预编译 stage0 |
| 目录布局 | Rust 风格结构：仓库 `benches/`（由 `benchmarks/` 改名）、`compiler/`、`library/std/src/`、`examples/`、`tests/`、`tools/`、`docs/`；`vela new` 脚手架为 `src/`、`tests/`、`examples/`、`benches/`；Vela 保留自有包管理器（`vela-pkg`、`vela.pkg`、`vela.lock`、`[dependency.<name>]`）；workspace fixture 仍用 `packages/`（由 `members` 显式列出） |
| 基准 | `benches/` 只有 Vela 基准源与 `benches/results/` 历史原始结果；C++ 对照源与旧 benchmark `.ps1` 此前已删除 |
| 仓库门禁 | `checkrepo` ok；**1,056 tracked files**；C/C++ 跟踪文件 0；ignored 0 |

仍未清除、也不隐藏的剩余债：

- **FFI 设计**：编译器 `llvm_c.vel` 的 130 个 extern（123 个 LLVM-C + 7 个
  `vela_*`）加 driver 的 `_exit`，x64 int 指针桥、显式 shim state handle、
  缺少 typed 能力封装与可移植 ABI 层，都不是成熟 FFI/OS 设计；typed
  `llvm-sys` 未做。std 的 47 个 extern 虽已收口到 `std.sys`/`sys/windows.vel`，
  但 `std.sys` 仍是 std 模块、平台仍只有 Windows、能力仍是词法 `unsafe`。
- **完整内存/指针模型（task-25，暂停未完成）**：无安全 `&T`/`&mut T`、
  生命周期/NLL、`Drop`/部分移动；typed raw pointers 仅标量 pointee、无
  provenance，越界/悬垂/双重释放仍是 UB 且未检测；安全 `std.mem` 仍暴露裸
  `int` 地址；数组/`str`/`bytes` 切片视图缺失（只有 `str` 的 `s[a:b]`/
  `s[a:]`）。task-25 完成前不得声称比 Rust 安全或生产成熟。
- **并发伪安全（task-38）**：`std.sync` 的 channel 仍是 `int` token；
  `Mutex`/`Condvar` 是 Copy typed handle 且公开 `to_word`/`from_word`
  （手工 cross-thread 契约，不安全）；`std.thread` 仍只有 `(int) -> None`
  单字入口，typed handle 无法跨线程；无 RAII/Send-Sync/泛型通道/typed thread
  spawn。
- **内存行为与 stdlib 审计（task-39）**：`std.encoding.base64_encode` 用
  f-string 反复拼接 O(n²)；Vela concat malloc 不释放，100KB 输入可膨胀到
  ~9GB（已发生内存耗尽死机）；stdlib 线性构建审计未做。
- **语言设计基线（task-40）**：宏/注解/元编程/条件编译/`import *`/re-export/
  `pub(crate)`/模块接口/泛型 trait 完整形态/切片等尚无完整设计基线文档。
- **构建/测试提速（task-19）**：全量 build ~5.5min、全量 tests ~10min；
  `-Dev` 单代开发快路径已加入 `tools/build.vel`（seed 解压 → 构建包工具 →
  check 编译器 workspace → 一次自编译 → 晋升 `build/vela.exe`，跳过 stage2
  IR/fixpoint/seed 重打包/包构建冒烟；实测 163s，产物与 `2d84e00` 已验证
  stage2 字节一致，SHA-256 `CF9F1F5C...`；**不是验收门禁**，验收仍须完整
  build+fixpoint+seed+测试）；`-TestOnly -Fast -Filter` 定向 4.5–17.3s；
  全量测试仍慢，并行测试/缓存待做；对比 rustc 100× 目标未测未达。
- **task-15 backlog**：内建清理、错误/诊断统一、语法补全。
- **编译器架构（task-36，in_progress）**：5 个 >2k 行模块与三个 SCC 簇、
  共享 VM/表/全局状态、import/pub 词法近似、`VM`/`Ctx`/`LG` 字段全 `pub`、
  无 `pub(package)`、std/tools 包化与根 workspace、增量/并行编译未做。
- **PowerShell stage0**：构建/测试/检查逻辑已在 Vela，但干净检出仍需要
  `build.ps1`/`seed.ps1`/`run.ps1`/`check-repository.ps1`；`seed.ps1` 是规范
  gzip 编解码（Vela 尚无 gzip 原语）。`fetch-llvm.ps1` 为可选下载器。
- **MSVC/UCRT 库目录**仍是链接输入；`benches/run_bench.vel` 仍自带 `find_vcvars`
  （不在构建路径）。
- **预编译 seed stage0**：单一、文档化、可复现，但仍是冷启动用的预编译二进制。
- **跨平台 / ABI**：OS 层与 LLVM-C 桥仍是 Windows x64 only。
- **P2 语言/运行时缺口**：async 方法、async lambda、Send/Sync、M:N 调度、
  标准库广度、跨平台、性能与编译速度测量。

当前工作顺序（2026-12-29）：

- **已完成/合入**：P0/P1（task-32/33/34/35）、task-37（`765ebc9`）、
  task-36 Phase 1–3b（`592cf6a`、`2d84e00`）；docs 同步已完成（本提交）。
- **下一步，按序**：llvm-sys typed ABI（编译器 `llvm_shim` 仍 x64 int 指针
  ABI）→ task-25 完整内存模型（安全 `&T`/`&mut T`、生命周期/NLL、`Drop`/
  部分移动；typed raw pointers 完整化；数组/`str`/`bytes` 切片视图；
  `std.mem` 裸地址收口；目前暂停未完成）→ task-38 `std.sync`/`std.thread`
  重做（RAII/Send-Sync/泛型通道/typed thread spawn）→ task-39 内存行为/
  base64 O(n²)/stdlib 线性构建审计 → task-40 完整语言设计基线（宏/注解/
  元编程/条件编译/`import *`/re-export/`pub(crate)`/模块接口/泛型 trait
  完整形态/切片等）→ task-19 构建/测试提速（`-Dev` 单代开发快路径已加，
  163s vs 全量 ~5.5min，非验收门禁；全量测试仍慢，并行测试/缓存待做；
  100× 未测未达）→ task-15 内建/诊断/语法 backlog。
- **持续进行**：task-36 仍 **in_progress**，剩余大模块/SCC 重构、共享
  VM/表/全局状态、import/pub 精确化与 `pub(package)`、std/tools 包化与根
  workspace、增量/并行编译按 lead 排期推进。

## 1. 用户目标

| 目标 | 含义 | 当前状态 |
|---|---|---|
| 对齐 Python 的便捷上手性 | 语法简单、可读、熟悉：`async/await`、字符串插值与拼接、`print`、`for`、import、解构，少仪式感；新特性不要求理解编译器内部。 | 设计约束，不是基准。保留便捷表面，重构实现。 |
| 运行时快于 C++ | 在声明的工作负载、机器和优化级别上，Vela 原生代码快于等价的 C++ 程序；打平、落后和方差都报告。 | **2026-12-25（`c373a46`）已测量，不作领先声明。** 启用 LLVM `default<O2>` 后，matmul 比其 `691819c` 自身快约 2.08×，但仍比 MSVC `/O2` C++ 串行慢约 15%；sieve 与未检查的 C++ 持平。C++ 对照源此前已删除；对当前树作任何结论前必须重新做同口径对照测量。原始数据与限制：[基线](PERFORMANCE_SAFETY_BASELINE.md) 与 `benches/results/`。 |
| 安全性至少对齐 Rust | 安全 Vela 无内存不安全、无静默 UB：索引/溢出/转换检查、安全代码无 null 与裸地址、无 use-after-free、FFI 受审计。 | **目标，尚未认证。** 边界/溢出/收窄测试通过，ownership/move 切片已合并；但安全 `&T`/`&mut T` 引用、生命周期/NLL 与 `Drop`/部分移动仍缺（task-25 暂停未完成）；typed raw pointers 仅标量 pointee、无 provenance，越界/悬垂/双重释放仍是 UB 且未检测；安全 `std.mem` 仍暴露裸 `int` 地址；数组/`str`/`bytes` 切片视图缺失（只有 `str` 的 `s[a:b]`/`s[a:]`）；`std.sync` 的 `Mutex`/`Condvar` 是 Copy typed handle 且公开 `to_word`/`from_word`，channel 仍是 `int` token（task-38）；`std.thread` 仅 `(int) -> None` 单字入口（task-38）。task-25/38 完成前不得声称比 Rust 安全或生产成熟。实测限制见 [基线](PERFORMANCE_SAFETY_BASELINE.md)。 |
| 高并发、低延迟、低占用 | 大量异步任务/连接复用少量 OS 线程；p50/p99 尾延迟低，单任务与空闲内存占用小。 | **目标，尚未测量。** 当前 async 是单线程协作式 FIFO（类型化 Future/Promise、cancel、TaskGroup）；`std.thread` 有真实 OS 线程但仅 `(int) -> None` 单字入口、typed handle 无法跨线程；无 Send/Sync、M:N 调度，尾延迟/占用测量未完成（task-38）。 |
| 编译速度达到 Rust 的 100 倍 | 匹配的源码、工具链与工作负载上，Vela 编译墙钟时间比 rustc 少 100 倍。 | **进取目标，尚无同口径 rustc 基线，未测未达。** 全量 build ~5.5min、全量 tests ~10min；`-Dev` 单代开发快路径已加入（163s，跳过 stage2 IR/fixpoint/seed 重打包/包构建冒烟，产物与 `2d84e00` stage2 字节一致；**不是验收门禁**）；`-TestOnly -Fast -Filter` 定向 4.5–17.3s。全量测试仍慢，并行测试/缓存待做（task-19）。实际差距更小就如实报告。 |

100× 不是口号。只有按下面协议可复现的结果才算数。

## 2. 测量协议

- **运行时**：记录 CPU、RAM、OS、LLVM 版本、优化级别、确切源码版本、输入、线程与
  设备；报告中位数/最好/最差。比较相同算法和相同检查语义，不能悄悄拿带检查
  Vela 对比未检查 C++。
- **并发/延迟/占用**：写清任务/连接数、限速；报告 p50/p95/p99 延迟、吞吐、峰值
  常驻内存、单任务内存、空闲占用、调度器/线程数；验证取消与关闭。
- **编译时间**：冷构建与热构建分开；记录编译器版本、参数、源码行数、前端和
  LLVM/LTO 耗时、确切命令。Rust 对比需编译等价工作并采用相同优化/输出目标。
- **安全性**：每条断言给出拒绝用例、期望诊断，并验证解释器与 LLVM 都执行该规则；
  显式 FFI 的不安全使用单独计数。
- 原始结果放在基准旁（`benches/results/`）或带日期的报告中；文档链接原始数据，
  不以散文代替测量。

## 3. 里程碑

### P0 — 完全自举收口（已完成，合并于 `6d0c60b`；以下为当时的历史基线，当前数据见第 0 节）

**按 [SELFHOST_CLOSURE.zh-CN.md](SELFHOST_CLOSURE.zh-CN.md) 的定义已达成：** 编译器、
运行期语义与标准库来自 Vela 源码或 Vela 编译器生成的代码；bootstrap/build/test/
check 逻辑在 Vela；没有 C/C++ 跟踪源；`runtime/` 已删除；LLVM-C 桥是手写 Vela；
唯一 tracked bootstrap 二进制有文档且可复现；PowerShell 缩为最小 stage0 启动器、
gzip 编解码和薄包装。这**不**意味着没有外部 ABI、没有 seed、没有脚本——剩余债
见第 0 节与 SELFHOST_CLOSURE。

已落地：

- **P0.1 LLVM-C shim → Vela（task-32，completed/merged `6dee340`）**：
  `runtime/vela_llvm_shim.c/.h`（3,925 行、102 声明）已删除，`runtime/` 目录与
  `tools/gen-shim-decls.ps1` 一并删除。`compiler/src/llvm_shim.vel`（3,562 行、
  131 个 `unsafe extern c def` LLVM-C 入口）承担桥接、句柄表、校验与缓冲。x64
  int 指针桥是诚实的 FFI 债。
- **P0.2 Vela-native bootstrap/build/test/check（task-33，completed/merged
  `6d0c60b`）**：`tools/build.vel`、`tools/check-repository.vel`、
  `tests/run_tests.vel` 承担构建、fixpoint、seed 重打包、测试与卫生检查逻辑。
  PowerShell 只剩 stage0/包装与 gzip 编解码（52/38/26/37 行）及可选
  `tools/fetch-llvm.ps1`（193 行）。构建/链接路径无 `cl.exe`/`vcvars`；
  MSVC/UCRT 库目录仍是链接输入。
- **P0.3 最小、可复现 seed（task-33，completed）**：唯一 tracked 二进制
  2,551,645 字节，SHA-256
  `307392C43F6502B34CC6A85C3417C8618E5FFE11FF6340F5CCDAFB7049012D16`；
  解压 7,907,328 字节，SHA-256
  `B34B2A14F39F4DB718824A1BFFA43FC9A6851BF95A452D1DD9400AB908E2F12A`。
  规范 gzip 编解码（`tools/seed.ps1`）、`/brepro` 链接与 `-RegenerateSeed` 记录在
  `compiler/bootstrap/README.md`。
- **P0.4 文档与门禁（task-35，completed）**：本路线图、SELFHOST_CLOSURE 与
  FEATURE_GAP_MATRIX 记录最终事实与剩余边界。

`6d0c60b` 的 P0 退出数据：C/C++ 跟踪文件 = 0；`runtime/` 已删除；C 运行时导出 = 0；
构建 fixpoint **51,019,172 bytes identical**；完整套件 **460 passed / 0 failed
（460 checks，868 captures）**；`checkrepo` ok，**1013 tracked files**；seed hash
已记录。剩余债（FFI 设计、PowerShell stage0 编解码、MSVC/UCRT 库目录、预编译 seed、
跨平台/LLVM-C ABI、编译器架构）见第 0 节与 SELFHOST_CLOSURE。

### P1 — Rust 风格项目/包目录结构（已完成，已合并）

**已达成（task-34，合并 `db1ea07`，最终 `6d0c60b`）：**

- 仓库顶层 `benchmarks/` 改名为 `benches/`；`benches/` 只含 Vela 基准源与
  `benches/results/`。
- `vela new` 脚手架生成标准 `src/`、`tests/`、`examples/`、`benches/` 目录；
  layout-dev 更新了包目标、夹具、manifest/golden 与路径引用，并同步了
  PACKAGES/README/ARCHITECTURE。
- Vela 保留自有包管理器与清单：`vela-pkg`、`vela.pkg`、`vela.lock`、
  `[dependency.<name>]`。这是目录结构对齐，不是克隆其他语言的包格式。workspace
  fixture 仍用 `packages/`（成员显式列出）。（历史：`6d0c60b` 时根仓库仍无
  `vela.pkg` 清单、编译器仍由 `tools/link-compiler.vel` 拼接；task-36 Phase 1/2
  已改为 `compiler/vela.pkg` 的 8 包 workspace，见第 0 节。）

### 已合入 — task-37 与 task-36 Phase 1–3b（task-36 整体仍 in_progress）

**状态：** task-37 于 `765ebc9` 合并；task-36 Phase 1/2/3a 于 `592cf6a`、Phase 3b
+ 检查器类型一致性修复 + vela-pkg 数组缓冲修正在 `2d84e00` 合并。task-36 仍
**in_progress**，不得标为完成；当前剩余与下一步见第 0 节，编译期证据见
[COMPILER_ARCHITECTURE.zh-CN.md](COMPILER_ARCHITECTURE.zh-CN.md)。

- **编译器架构已交付**：`compiler/pkgs` 下 8 包、38 模块，真实 file=module/
  import/pub，包级 DAG 无环；`tools/link-compiler.vel` 与 `build/compiler.vel`
  已删除；`llvm_backend`（11 模块）、`sema`（6）、`interp`（4）、`syntax`（3）、
  `llvm_shim`（3）、`driver`（4）、`core`（5）、`lexer`（2）；checkrepo 有
  `compiler/pkgs` 布局门禁与模块行数棘轮。
- **仍开放**：`interp_exec`（2,202）、`lower_expr`（2,163）、`generics`（2,125）、
  `parse_grammar`（2,072）、`resolver`（2,022）五个 >2,000 行模块与三个强连通簇
  的调用形状重构；共享 VM/表/全局状态；import/pub 词法级近似；`VM`/`Ctx`/`LG`
  字段全 `pub`、无 `pub(package)`；std/tools 包化与根 workspace；增量/并行编译。
- **FFI/OS 边界**：编译器 `llvm_c.vel` 的 130 个 extern（123 个 LLVM-C + 7 个
  `vela_*`）加 driver 的 `_exit` 仍是 x64 int 指针桥（typed `llvm-sys` 未做）；
  std 的 47 个 extern 已收口到 `std.sys`/`sys/windows.vel`（安全 typed 门面、
  业务模块 0 extern），但 `std.sys` 仍是 std 模块、Windows-only、能力仍是词法
  `unsafe` + 人工契约；`std.mem` 仍是 raw-address 底层，`std.sync` 的 channel
  仍是 `int` token、`Mutex`/`Condvar` 是 Copy typed handle 且公开
  `to_word`/`from_word`（不安全，task-38），`std.thread` 仅 `(int) -> None`
  单字入口（task-38）。
- **相关剩余债**：PowerShell stage0 包装与 gzip 编解码、MSVC/UCRT 库目录、预编译
  seed stage0、跨平台/LLVM-C ABI；在后续任务移除或重设计前保持开放。

### P2 — 语言、运行时、安全与证据（task-36 剩余与后续排期）

#### P2.1 语言 0.2 规范与前端

- **task-40：先产出完整语言设计基线（docs）**：宏、注解、元编程、条件编译、
  `import *`、re-export、`pub(crate)`、模块接口、泛型 trait 完整形态、切片等
  目前没有完整设计基线；先写基线再实现，避免边写实现边补规范。
- 把 [REDESIGN.zh-CN.md](REDESIGN.zh-CN.md) 变成可执行的语法、类型和运行时规则；
  实现前先写正反一致性用例，包含 Unicode 字符串索引/切片、f-string 格式错误、
  异步取消。
- 实现泛型/trait（泛型 enum/method、trait objects、默认方法、supertrait、关联
  类型）、模块/重新导出规则、`Result`/`Option`/`?`、字符串模型、类型化格式化与
  `Writer`、类型化 `Future[T]`/`Task[T]`。保留 `async/await`、字符串 `+`/`+=`、
  `f"..."`、`print`、`elif`、`pass`、解构和 `errdefer` 的便利，但通过共享
  trait/运行时接口实现，而不是编译器按类型分派的表。
- 内建清理、错误/诊断统一与语法补全（task-15）：把 print/math/string/array/io/env/
  process 原语迁到类型化 stdlib API；default/keyword/varargs/splat、推导式、
  装饰器/上下文管理器、字面量/运算符/切片表面、typed parallel-for/结构化迭代。

#### P2.2 安全与内存模型

- 重启 task-25：安全 `&T`/`&mut T` 引用、生命周期/NLL 借用检查、跨调用/返回/字段/
  数组的别名约束、`Drop`/部分移动、真正的 non-null 引用；raw pointers 不算安全
  引用。补齐 typed raw pointers 的 provenance/边界检查（当前仅标量 pointee、无
  provenance，越界/悬垂/双重释放仍是 UB 且未检测）；为数组/`str`/`bytes` 增加
  切片视图（当前只有 `str` 的 `s[a:b]`/`s[a:]`）；把 `std.mem` 的裸 `int` 地址
  底层 API 收进安全边界。
- 加固 FFI 边界：capability 值/句柄及其生命周期、模块级策略、unsafe 方法、typed
  pointer ABI；减少安全代码中的 `mem`/`extern c` 逃逸口。

#### P2.3 Async 与并发

- 补齐 async 方法、`async lambda`、`Array[Future[T],N]`/嵌套 Future、取消超时/原因
  分类、task-local 取消、group 结果流、阻塞同步调用的取消检查点、长期运行记录
  回收/GC。
- task-38：重做 `std.sync`/`std.thread`——RAII/作用域句柄、静态 Send/Sync、泛型
  通道、typed thread spawn；消除 `Mutex`/`Condvar` 公开 `to_word`/`from_word`
  的伪安全平面，channel 不再只传 `int` token，typed handle 可跨线程。
- 静态 Send/Sync 与类型化 M:N 运行时：取消、超时、任务组、通道、背压；测量低占用
  和尾延迟并验证取消/关闭。

#### P2.4 运行时与标准库

- Unicode `str`、拥有型 `String`/builder、类型化插值与格式化、`io.Writer`；
  `Result`/`?`；编译器和标准库先迁移。
- 成熟标准库：哈希 Map/Set/Deque/Heap、文件元数据/异步 IO、JSON/HTTP/TLS、时区、
  日志、测试框架、随机、压缩、统一错误模型；详见 STD_AUDIT、TEXT_FMT_IO、
  OWNED_TEXT_COLLECTIONS_FILEIO。
- task-39：修复 `std.encoding.base64_encode` 的 O(n²) f-string 拼接；审计 Vela
  concat malloc 不释放导致的 100KB→~9GB 内存膨胀；做 stdlib 线性构建审计。

#### P2.5 跨平台

- 把 Windows-only OS ABI 用法（Win32/UCRT 细节）替换为面向 Windows/Linux/macOS 的
  可移植平台层；可移植的 build/test/check 工具与 CI；只保留隔离的、不可避免的
  OS ABI。跨平台 LLVM-C ABI 层也在此完成，不再按 Windows x64 int 指针契约编译。

#### P2.6 性能、编译速度与证据

- 按声明的工作负载、机器和优化级别对比 C++ 运行时基准；报告打平/落后/方差。C++
  对照源此前已删除；在 `benches/` 下恢复或补充匹配的对照程序后，才能对当前树
  下结论。
- 并发/吞吐/p99 延迟/内存占用基准。
- 编译耗时对比 rustc，拆分冷/热时间、编译器版本、参数、源码行数、前端和
  LLVM/LTO 耗时；补充阶段剖析和真实架构工作（task-19：`-Dev` 单代开发快路径已加
  ——163s vs 全量 ~5.5min，跳过 stage2 IR/fixpoint/seed 重打包/包构建冒烟，产物
  与已验证 `2d84e00` stage2 字节一致，**不是验收门禁**；全量测试仍慢，并行测试/
  缓存/增量模块/前端缓存、安全前提下的并行 lowering、冷调试/测试构建在合适处
  避免 O2、去重、更快的 IR 管线、缓存 stdlib/类型信息待做）。100× 是进取目标，
  未测未达；实际差距更小就如实报告。
- 新语义的安全拒绝语料，解释器与 LLVM 都验证；显式 unsafe FFI 单独计数。门槛
  通过前如实报告目标状态。

## 4. 非目标

- 为了让语言看起来精简而删除 Python 风格的便捷特性。
- 保留 0.1 原型语法或第二套 C 后端。
- 本仓库包含 IDE 插件/GUI。
- 用编译器内建或类型特判来冒充公共库行为。
- 用散文、挑选的小样本或未通过的测量门槛宣称速度/安全/自举达标。
- 用其他语言的清单格式替换 Vela 自有包管理器/清单；只借鉴目录结构约定。
- 把预编译 seed stage0、PowerShell stage0 包装/gzip 编解码、MSVC/UCRT 库目录或
  x64 int 指针 LLVM-C 桥当作已清除或成熟，直到它们被重设计。
- 在 task-25/task-38 完成前声称 Vela 比 Rust 安全、并发模型成熟或达到生产级；
  把 8 包 workspace 说成最终架构；把 `-Dev` 开发快路径当作验收门禁。
