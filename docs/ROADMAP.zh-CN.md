# Vela 路线图与测量目标

Vela 是一门新语言，不对 0.1 原型承担兼容义务。它应当**像 Python 一样简单易用**，
同时在原生性能、并发、安全与编译速度上具备竞争力。本路线图取代历史计划和会话
记录，严格区分实测基线、进行中的工作与目标；未完成的事项不写成已完成。

## 0. 当前最高优先级与基线（main `12f0a00`，2026-12-28）

**当前唯一最高优先级是 Vela 完全自举**：编译器、运行期语义与标准库来自 Vela 源码
或 Vela 编译器生成的代码，bootstrap/build/test/check 由 Vela 工具执行，只保留最小
可复现 seed 与不可避免的平台 ABI。并行的目录对齐工作采用 Rust 风格的工程/包目录
结构，但**保留 Vela 自有包管理器**（`vela-pkg`、`vela.pkg`、`vela.lock`、
`[dependency.<name>]`）。严格定义、剩余非 Vela 文件清单与分阶段验收见
[SELFHOST_CLOSURE.zh-CN.md](SELFHOST_CLOSURE.zh-CN.md)。

`12f0a00` 实测事实：

| 事实 | 值 |
|---|---|
| C 运行时导出 | **0**（0 个 `vela_llvm_*` + 0 个 raw `vela_*`） |
| 运行期 C 文件 | `runtime/vela_runtime.h` 与 `runtime/vela_llvm_runtime.c` 已删除；链接器不再接收 runtime object；`runtime/` 只剩 LLVM-C shim：`vela_llvm_shim.c`（3,162 行）+ `.h`（763 行）= 3,925 行，102 个声明 |
| 编译器 | `compiler/src/*.vel`，Vela 实现；LLVM 是唯一原生后端 |
| 基准 | C++ 源（`benchmarks/matmul.cpp`、`sieve.cpp`）与旧 benchmark `.ps1` 已删除；`benchmarks/` 只有 Vela 源与历史原始结果 |
| IR 不动点 | **49,987,412 bytes identical** |
| 完整测试 | **460 passed / 0 failed**（460 checks，868 captures，含 `selfhost_fixpoint`） |
| Seed | `compiler/bootstrap/vela-seed.exe.gz`，预编译原生编译器，2,510,943 字节，SHA-256 `48CD060BE327FB574914DE666B6E89B121A6BE10A9D7E1EBBBF3A6056E3E6D8C` |
| 仓库门禁 | `checkrepo` ok；1011 tracked files |

仍未清除、不得写成已完成：LLVM-C shim C 文件；5 个 PowerShell 脚本
（`tools/build.ps1`、`tools/check-repository.ps1`、`tools/fetch-llvm.ps1`、
`tools/gen-shim-decls.ps1`、`tests/run.ps1`）；构建中的 MSVC `cl.exe`/`vcvars64`、
LLVM 23.1.1（`LLVM-C.dll`、`lld-link`、头文件）与 Windows SDK/UCRT 库；预编译
seed；Windows-only 平台假设。**C 运行时导出为 0 不等于“零 C 文件”，也不等于“完全
自举”。**

当前工作（2026-12-28）：

- **P0 自举收口，进行中**：task-32 shim-dev——LLVM-C shim C→Vela，若可行删除最后的
  C 源；task-33 bootstrap-dev——Vela-native build/test/check/bootstrap 工具，去掉
  PowerShell 与 MSVC `cl`，seed 最小可复现；task-35 docs-dev——路线图、收口计划与
  状态同步。
- **P1 目录布局，进行中**：task-34 layout-dev——Rust 风格项目/包目录结构对齐：仓库
  `benchmarks/`→`benches/`，标准包脚手架 `src/`、`tests/`、`examples/`、`benches/`，
  Vela 自有包管理器与清单格式不变。`12f0a00` 尚未迁移。
- **暂停 / backlog**：task-25 安全 `&T`/`&mut T` 引用与生命周期在自举主线完成后
  重启；task-19 编译速度、task-15 内建/诊断/语法 backlog 待办。

## 1. 用户目标

| 目标 | 含义 | 当前状态 |
|---|---|---|
| 对齐 Python 的便捷上手性 | 语法简单、可读、熟悉：`async/await`、字符串插值与拼接、`print`、`for`、import、解构，少仪式感；新特性不要求理解编译器内部。 | 设计约束，不是基准。保留便捷表面，重构实现。 |
| 运行时快于 C++ | 在声明的工作负载、机器和优化级别上，Vela 原生代码快于等价的 C++ 程序；打平、落后和方差都报告。 | **2026-12-25（`c373a46`）已测量，不作领先声明。** 启用 LLVM `default<O2>` 后，matmul 比其 `691819c` 自身快约 2.08×，但仍比 MSVC `/O2` C++ 串行慢约 15%；sieve 与未检查的 C++ 持平。C++ 对照源已在 `12f0a00` 删除；对当前树作任何结论前必须重新做同口径对照测量。原始数据与限制：[基线](PERFORMANCE_SAFETY_BASELINE.md)。 |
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
- 原始结果放在基准旁或带日期的报告中，文档链接原始数据，不以散文代替测量。

## 3. 里程碑

### P0 — 完全自举收口（最高优先级，进行中）

**目标：** Vela 编译器、运行期语义与标准库来自 Vela 源码或 Vela 编译器生成的代码；
bootstrap/build/test/check 由 Vela 工具从最小、可复现的 seed 运行；仓库没有实现
Vela 语义的 C/C++ 代码，只保留不可避免的平台 ABI。

#### P0.1 LLVM-C shim → Vela（task-32，进行中）

- 把 `runtime/vela_llvm_shim.c/.h`（3,925 行、102 个声明）用 typed raw pointers 与
  `unsafe extern c` 迁入 Vela。
- 删除 C shim 及其头文件；若可行同时删除 `gen-shim-decls.ps1` 依赖。仓库应没有
  C/C++ 源，除非是真正不可避免的最小 ABI；此类例外必须逐个列出原因与验收标准，
  不能计为“已删除”。
- 验收：不再有 C shim（或只剩文档化的最小例外）；Vela 编译器可构建、可运行；
  fixpoint 逐字节一致；完整套件全绿且不劣于 460/0（868 captures）；`checkrepo` ok；
  seed 大小/SHA-256 已更新并记录。

#### P0.2 Vela-native bootstrap/build/test/check 工具（task-33，进行中）

- 把 bootstrap、build、test、check 逻辑移入可由 seed 运行的 Vela 工具。
- 移除 PowerShell，或缩到最小且文档化的 stage0 包装；通过定位 Windows SDK/UCRT
  库并用显式库路径调用 `lld-link`，去掉 MSVC `cl.exe`/`vcvars64` 依赖。P0.1 落地前
  允许用 `cl` 编译 shim C；落地后不应再需要。
- seed 成为唯一文档化的预编译 stage0 资产；可复现性与最小化是交付内容。

#### P0.3 最小、可复现 seed（task-33，进行中）

- 只追踪一个引导二进制（`compiler/bootstrap/vela-seed.exe.gz`），内容只含引导
  编译器本身——不含 LLVM、预编译标准库缓存、测试产物或第二个编译器。
- 记录其大小与 SHA-256，并写明如何由上一代重建。重建必须复现 fixpoint；二进制
  hash 是否可复现要连同确切条件（例如压缩元数据）一起报告，不能默认成立。
- seed 是冷启动 stage0，不是生产后端。

#### P0.4 文档与门禁（task-35 + lead）

- 让本路线图、[SELFHOST_CLOSURE.zh-CN.md](SELFHOST_CLOSURE.zh-CN.md)、
  [FEATURE_GAP_MATRIX.zh-CN.md](FEATURE_GAP_MATRIX.zh-CN.md) 与布局相关文档和实测
  事实保持一致。
- 每个剩余非 Vela 文件与外部依赖都列出职责及移除/替代验收标准。

#### P0 退出条件（实测，不是散文）

- C 运行时导出为 0，且没有 C/C++ 源实现 Vela 运行期或工具链语义。理想情况是仓库
  零 C/C++ 源；任何不可避免的最小 ABI 例外必须有证据清单。
- 干净检出 + 文档化 seed + 不可避免的 LLVM/SDK 依赖即可通过 Vela 工具运行
  bootstrap/build/test/check。PowerShell 已移除，或只留最小且文档化的 stage0
  包装；不依赖 MSVC `cl.exe`/`vcvars`。
- LLVM IR 不动点逐字节一致；完整套件全绿且不劣于 460/0（868 captures）；`checkrepo`
  ok。
- seed 大小与 SHA-256 有记录，按文档流程可复现重建。
- 文档已同步；shim、seed、PowerShell 或 MSVC 驱动的构建在真正清除前不得写成已清除。

### P1 — Rust 风格项目/包目录结构（进行中，task-34）

**目标：** 让仓库与生成项目的目录结构对齐成熟的 Rust 约定，但不替换 Vela 自有包
管理器或清单格式。

- 保留 `compiler/`、`library/std/src/`，以及 Vela 包管理器：`vela-pkg`、`vela.pkg`、
  `vela.lock`、`[dependency.<name>]`。这是目录结构对齐，不是克隆其他语言的包格式。
- 目标：仓库 `benchmarks/` 改为 `benches/`；`vela new` 生成标准 `src/`、`tests/`、
  `examples/`、`benches/`；夹具、manifest/golden 与路径引用同步更新。
- `12f0a00` 状态：尚未迁移（树仍使用 `benchmarks/`、`vela.pkg` 和当前工作区夹具
  布局）。task-34 进行中；layout-dev 负责 PACKAGES/README/ARCHITECTURE 的路径更新，
  task-35 不声称迁移已完成。
- 验收：路径映射有文档；脚手架与夹具一致；完整套件、fixpoint、`checkrepo` 全绿；
  剩余偏差如实列出。

### P2 — 语言、运行时、安全与证据（P0/P1 主线之后）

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
  OS ABI。

#### P2.6 性能、编译速度与证据

- 按声明的工作负载、机器和优化级别对比 C++ 运行时基准；报告打平/落后/方差。C++
  对照源已在 `12f0a00` 删除；在 `benches/` 下恢复或补充匹配的对照程序后，才能
  对当前树下结论。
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
- 把预编译 seed、LLVM-C shim 或 PowerShell/MSVC 驱动的构建当作完全自举。
