# Vela 路线图与测量目标

Vela 是一门新语言，不对 0.1 原型承担兼容义务。它应当**像 Python 一样简单易用**，
同时在原生性能、并发、安全与编译速度上具备竞争力。本路线图取代历史计划和会话
记录，严格区分实测基线、已完成里程碑、下一步工作与目标；未完成的事项不写成已完成。

## 0. 当前状态与实测基线（main `6d0c60b`，2026-12-28）

`6d0c60b` 已合并 **P0 完全自举收口**（task-32、task-33）与 **P1 Rust 风格项目/包
目录结构**（task-34）；task-35 完成了对应文档。下一步是 **task-36：编译器架构重构
＋ FFI/OS 边界重设计**——它已 ready 但**尚未开始**：arch-dev 处于暂停状态，只有
lead 重启后才开始。语言、安全、并发、标准库、跨平台与性能等长期目标仍在 P2。
严格的自举定义与剩余边界清单见 [SELFHOST_CLOSURE.zh-CN.md](SELFHOST_CLOSURE.zh-CN.md)。

`6d0c60b` 实测事实：

| 事实 | 值 |
|---|---|
| C/C++ 跟踪文件 | **0**；`runtime/` 目录已删除；`tools/gen-shim-decls.ps1` 已删除；C 运行时导出仍为 **0** |
| LLVM-C 桥 | `compiler/src/llvm_shim.vel`：3,562 行手写 Vela，含 **131 个 `unsafe extern c def` LLVM-C 入口**；指针/handle 按 Windows x64 C ABI 以 `int` 跨边界（int-pointer bridge）——这是明确的 **FFI 债**，不是成熟 FFI 设计 |
| 编译器结构 | `compiler/src` 仍是 **13 个扁平 `.vel` 文件**（约 4.4 万行，含 3,562 行 shim），**0 `import`、0 `pub`**；`tools/link-compiler.vel` 仍把它们拼成单个源文件（task-36 对象） |
| 构建/测试/检查工具 | Vela：`tools/build.vel` 650 行、`tools/check-repository.vel` 389 行、`tests/run_tests.vel` 892 行；另有 `tools/link-compiler.vel` 178 行、`tools/vela-pkg.vel` 2,490 行 |
| 剩余 PowerShell | 4 个必需的 stage0/包装脚本加 1 个可选下载器：`tools/build.ps1` 52 行（stage0 启动器）、`tools/seed.ps1` 38 行（gzip 编解码）、`tests/run.ps1` 26 行、`tools/check-repository.ps1` 37 行；可选 `tools/fetch-llvm.ps1` 193 行 |
| 工具链边界 | 构建/链接路径没有 `cl.exe`/`vcvars`；MSVC/UCRT 库目录（`libcmt.lib` 等）仍是链接输入；`benches/run_bench.vel` 仍自带 `find_vcvars`（不在构建路径） |
| 外部 ABI | LLVM 23.1.1（`LLVM-C.dll`、`LLVM-C.lib`、`lld-link`、头文件）与 Windows x64 ABI 仍是外部依赖；`library/std/src` 仍有 **48 个分散的 `unsafe extern c def`**，分布在 5 个模块（net 18、mem 16、sync 9、thread 3、fs 2） |
| IR 不动点 | **51,019,172 bytes identical** |
| 完整测试 | **460 passed / 0 failed**（460 checks，868 captures，含 `selfhost_fixpoint`） |
| Seed | `compiler/bootstrap/vela-seed.exe.gz`：**2,551,645 字节**，SHA-256 `307392C43F6502B34CC6A85C3417C8618E5FFE11FF6340F5CCDAFB7049012D16`；解压 `build/vela.exe`：**7,907,328 字节**，SHA-256 `B34B2A14F39F4DB718824A1BFFA43FC9A6851BF95A452D1DD9400AB908E2F12A`；唯一 tracked 二进制，确定性 gzip 编解码 + `/brepro`，`-RegenerateSeed` 已验证可复现（`compiler/bootstrap/README.md`）；仍是预编译 stage0 |
| 目录布局 | Rust 风格结构：仓库 `benches/`（由 `benchmarks/` 改名）、`compiler/`、`library/std/src/`、`examples/`、`tests/`、`tools/`、`docs/`；`vela new` 脚手架为 `src/`、`tests/`、`examples/`、`benches/`；Vela 保留自有包管理器（`vela-pkg`、`vela.pkg`、`vela.lock`、`[dependency.<name>]`）；workspace fixture 仍用 `packages/`（由 `members` 显式列出） |
| 基准 | `benches/` 只有 Vela 基准源与 `benches/results/` 历史原始结果；C++ 对照源与旧 benchmark `.ps1` 此前已删除 |
| 仓库门禁 | `checkrepo` ok；**1013 tracked files** |

仍未清除、也不隐藏的剩余债：

- **FFI 设计**：`compiler/src/llvm_shim.vel` 中 131 个 LLVM-C extern，加上标准库
  48 个分散 extern；x64 int 指针桥、显式 shim state handle、缺少可移植 ABI 层，
  都不是成熟 FFI/OS 设计。目标为 `sys/pal` + `llvm-sys`（task-36）。
- **PowerShell stage0**：构建/测试/检查逻辑已在 Vela，但干净检出仍需要
  `build.ps1`/`seed.ps1`/`run.ps1`/`check-repository.ps1`；`seed.ps1` 是规范
  gzip 编解码（Vela 尚无 gzip 原语）。`fetch-llvm.ps1` 为可选下载器。
- **MSVC/UCRT 库目录**仍是链接输入；`benches/run_bench.vel` 仍自带 `find_vcvars`
  （不在构建路径）。
- **预编译 seed stage0**：单一、文档化、可复现，但仍是冷启动用的预编译二进制。
- **跨平台 / ABI**：OS 层与 LLVM-C 桥仍是 Windows x64 only。
- **编译器架构**：13 个扁平文件、0 `import`、0 `pub`，由 `link-compiler.vel` 拼接；
  根仓库仍没有 `vela.pkg` 清单（包使用 Vela 包管理器）。
- **P2 语言/运行时缺口**：安全引用/生命周期、async 方法、Send/Sync、M:N 调度、
  标准库广度、跨平台、性能与编译速度测量。

当前工作顺序（2026-12-28）：

- **已完成/合入**：task-32 shim-dev（`6dee340`）、task-33 bootstrap-dev
  （`6d0c60b`）、task-34 layout-dev（`db1ea07`）、task-35 docs-dev（已合入）。
- **下一步 / ready，lead 重启 arch-dev 前未开始**：task-36 编译器架构重构与
  FFI/OS 边界重设计。
- **暂停**：task-25 安全 `&T`/`&mut T` 引用与生命周期（ref2-dev）。
- **backlog**：task-19 编译速度；task-15 内建/诊断/语法。

## 1. 用户目标

| 目标 | 含义 | 当前状态 |
|---|---|---|
| 对齐 Python 的便捷上手性 | 语法简单、可读、熟悉：`async/await`、字符串插值与拼接、`print`、`for`、import、解构，少仪式感；新特性不要求理解编译器内部。 | 设计约束，不是基准。保留便捷表面，重构实现。 |
| 运行时快于 C++ | 在声明的工作负载、机器和优化级别上，Vela 原生代码快于等价的 C++ 程序；打平、落后和方差都报告。 | **2026-12-25（`c373a46`）已测量，不作领先声明。** 启用 LLVM `default<O2>` 后，matmul 比其 `691819c` 自身快约 2.08×，但仍比 MSVC `/O2` C++ 串行慢约 15%；sieve 与未检查的 C++ 持平。C++ 对照源此前已删除；对当前树作任何结论前必须重新做同口径对照测量。原始数据与限制：[基线](PERFORMANCE_SAFETY_BASELINE.md) 与 `benches/results/`。 |
| 安全性至少对齐 Rust | 安全 Vela 无内存不安全、无静默 UB：索引/溢出/转换检查、安全代码无 null 与裸地址、无 use-after-free、FFI 受审计。 | **目标，尚未认证。** 边界/溢出/收窄测试通过，ownership/move 切片已合并；但安全 `&T`/`&mut T` 引用、生命周期/NLL 与 `Drop` 仍缺（task-25 暂停）；`mem`/`extern c` 仍是逃逸口。实测限制见 [基线](PERFORMANCE_SAFETY_BASELINE.md)。 |
| 高并发、低延迟、低占用 | 大量异步任务/连接复用少量 OS 线程；p50/p99 尾延迟低，单任务与空闲内存占用小。 | **目标，尚未测量。** 当前 async 是单线程协作式 FIFO（类型化 Future/Promise、cancel、TaskGroup）；M:N 调度、Send/Sync 与尾延迟/占用测量未完成。 |
| 编译速度达到 Rust 的 100 倍 | 匹配的源码、工具链与工作负载上，Vela 编译墙钟时间比 rustc 少 100 倍。 | **进取目标，尚无同口径 rustc 基线。** 小程序的构建时间记录在 2026-12-25 基线中；当时整编译器 `default<O2>` 的 IR 生成每代耗时 19–20 s。task-19 待办。实际差距更小就如实报告。 |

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

### P0 — 完全自举收口（已完成，合并于 `6d0c60b`）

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
  fixture 仍用 `packages/`（成员显式列出）；根仓库仍无 `vela.pkg` 清单，编译器
  仍由 `tools/link-compiler.vel` 拼接（task-36 范围）。

### 下一步 — task-36 编译器架构重构与 FFI/OS 边界重设计（ready；未开始）

**状态：** ready；**未开始**，等 lead 重启 arch-dev。

- **编译器架构**：`compiler/src` 仍是 13 个扁平 `.vel` 文件（约 4.4 万行，含
  3,562 行 shim）、0 `import`、0 `pub`；`tools/link-compiler.vel` 把它们拼成单个
  源文件。目标：真实文件模块、显式 import/可见性、拆分编译组件与 LLVM-C 桥，
  减少共享全局表与拼接。
- **FFI/OS 边界**：`compiler/src/llvm_shim.vel` 的 131 个 `unsafe extern c def`
  LLVM-C 入口，加上标准库 48 个分散 extern（net 18、mem 16、sync 9、thread 3、
  fs 2）；x64 int 指针桥不是可移植 ABI 层。目标 `sys/pal` + `llvm-sys`，设计
  能力/句柄边界，把 OS 调用收进 PAL，而不是散落 extern。
- **相关剩余债**：PowerShell stage0 包装与 gzip 编解码、MSVC/UCRT 库目录、预编译
  seed stage0、跨平台/LLVM-C ABI；在后续任务移除或重设计前保持开放。
- **验收**由 lead/arch-dev 在工作开始时定义；至少必须保持 fixpoint、460/0 套件与
  checkrepo 全绿，并如实报告最终模块结构、extern 清单与剩余非 Vela 依赖。

### P2 — 语言、运行时、安全与证据（task-36/lead 排期之后）

#### P2.1 语言 0.2 规范与前端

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
  数组的别名约束、`Drop`/部分移动、真正的 non-null 引用。raw pointers 不算安全引用。
- 加固 FFI 边界：capability 值/句柄及其生命周期、模块级策略、unsafe 方法、typed
  pointer ABI；减少安全代码中的 `mem`/`extern c` 逃逸口。

#### P2.3 Async 与并发

- 补齐 async 方法、`async lambda`、`Array[Future[T],N]`/嵌套 Future、取消超时/原因
  分类、task-local 取消、group 结果流、阻塞同步调用的取消检查点、长期运行记录
  回收/GC。
- 静态 Send/Sync 与类型化 M:N 运行时：取消、超时、任务组、通道、背压；测量低占用
  和尾延迟并验证取消/关闭。

#### P2.4 运行时与标准库

- Unicode `str`、拥有型 `String`/builder、类型化插值与格式化、`io.Writer`；
  `Result`/`?`；编译器和标准库先迁移。
- 成熟标准库：哈希 Map/Set/Deque/Heap、文件元数据/异步 IO、JSON/HTTP/TLS、时区、
  日志、测试框架、随机、压缩、统一错误模型；详见 STD_AUDIT、TEXT_FMT_IO、
  OWNED_TEXT_COLLECTIONS_FILEIO。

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
  LLVM/LTO 耗时；补充阶段剖析和真实架构工作（task-19：增量模块/前端缓存、安全前提
  下的并行 lowering、冷调试/测试构建在合适处避免 O2、去重、更快的 IR 管线、缓存
  stdlib/类型信息）。100× 是进取目标，实际差距更小就如实报告。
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
