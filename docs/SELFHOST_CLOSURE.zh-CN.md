# Vela 完全自举收口：定义、剩余非 Vela 清单与验收

状态基线：main `12f0a00`（2026-12-28）。本文严格区分“已经达成”“进行中”“目标”。
先给结论：**C 运行时语义与导出已经清零，编译器与运行期语义由 Vela 源码或 Vela
编译器生成的 LLVM IR 承担；但仓库仍有 LLVM-C shim C、预编译 seed 与
PowerShell/MSVC 驱动的工具链，因此尚未完全自举。**

关联文档：[ROADMAP.zh-CN.md](ROADMAP.zh-CN.md) ·
[FEATURE_GAP_MATRIX.zh-CN.md](FEATURE_GAP_MATRIX.zh-CN.md) ·
[RUNTIME_SELFHOST.zh-CN.md](RUNTIME_SELFHOST.zh-CN.md) ·
[ARCHITECTURE.zh-CN.md](ARCHITECTURE.zh-CN.md) ·
[PACKAGES.zh-CN.md](PACKAGES.zh-CN.md)

## 1. 严格定义

“完全自举”在本仓库指以下条件同时成立，缺一不可：

1. **语言实现自举**：词法、语法、模块、泛型、类型检查、解释器、LLVM IR 生成与
   驱动来自 `compiler/src/*.vel`（Vela）；没有用 C/C++ 或其他语言实现的 Vela
   编译器，也没有旧 C 代码生成器路径。
2. **运行期语义自举**：边界检查、算术/溢出、字符串/文本、集合、错误、arena/内存
   策略、文件/进程 IO、OS 并发、runtime 句柄表与 async/Promise 执行器语义由 Vela
   源码或 Vela 编译器生成的 LLVM IR（`vl$*` helper）承担；不存在实现这些语义的
   自研 C runtime。
3. **工具链自举**：日常 bootstrap、build、test、check 逻辑由 Vela 工具实现，并能
   由 seed 运行；PowerShell 已移除，或只剩一个最小、文档化、不可省略的 stage0
   启动器；正常构建不依赖 MSVC `cl.exe`/`vcvars64`。
4. **引导最小且可复现**：仓库只追踪一个预编译引导编译器（seed），它是冷启动用的
   stage0，不是生产后端，也不是 C 生成物；seed 的大小、SHA-256、来源与重建方法
   有记录；按文档流程用 seed 重建下一代时，IR 不动点成立、行为一致。
5. **剩余非 Vela 边界最小且有清单**：若存在无法消除的最小 ABI 绑定（例如 LLVM-C
   或 OS ABI），必须逐个文件列出职责、必要性、大小与验收标准，并与 Vela 语义实现
   分开计数；不得把这类文件算作“Vela 实现”。
6. **门禁可复核**：IR 不动点、完整测试、`checkrepo` 与 seed 记录都能重复；文档
   数字与命令一致。

目录布局对齐（P1，task-34）与完全自举（P0，task-32/33）是两条并行验收线：
布局不对齐不改变自举是否成立，但它是当前并行的工程目标，验收见第 6 节 Stage 3。

### 1.1 不等于什么

- “C 运行时导出 0” ≠ “零 C 文件” ≠ “完全自举”。
- “seed 不是 C 生成物” ≠ “seed 可以省略” ≠ “seed 已最小可复现”。
- “测试运行器用 Vela 写（`tests/run_tests.vel`）” ≠ “构建/测试/检查工具链已
  Vela 化”。
- “LLVM 依赖不可避免” ≠ “保留自研 C runtime 或任意 C 工具合理”；不可避免性必须
  逐项证明并收窄。
- “零外部依赖”不是目标本身：系统链接器、libc/OS ABI 与 LLVM 后端是原生语言的
  必要外部依赖，见下节。

## 2. 类比 Rust stage0 与 LLVM：哪些依赖不可避免

Rust 的自举同样不是零外部依赖：bootstrap 需要预编译的 stage0 编译器
（stage0 → stage1 → stage2 逐级构建并比较）；rustc 以 LLVM 为代码生成后端
（通过 LLVM 绑定/包装调用）；最终产物依赖系统链接器、libc 与 OS 接口；部分平台
底层与编译器内建由 C、汇编或 LLVM 提供。Vela 的对应关系：

| 依赖 | Rust 的对应 | Vela 当前（`12f0a00`） | 判断 |
|---|---|---|---|
| 代码生成后端与链接器 | LLVM 后端；系统链接器 | libLLVM（`LLVM-C.dll`）、`lld-link`、LLVM-C 头/绑定；LLVM 23.1.1 | **不可避免的外部后端/链接器依赖**；必须隔离并固定版本 |
| 系统 ABI | libc/OS 调用、平台库；std 的平台特定底层 | UCRT/Win32（线程、锁、条件变量、文件、Winsock、TLS 等）与系统链接库 | **不可避免的平台边界**；只做参数转交，不实现语言语义；跨平台见 P2.5 |
| stage0 引导 | 预编译 stage0 编译器 | 预编译 `compiler/bootstrap/vela-seed.exe.gz`；由上一代 seed 构建下一代并比较 fixpoint | **不可避免的冷启动二进制**；但必须最小、单一、文档化、可复现、有 hash |
| 构建/测试驱动 | Rust 实现的 bootstrap/build 工具 | 当前 `tools/build.ps1` 等 PowerShell 脚本编排；Vela 侧已有 `tests/run_tests.vel`、`tools/vela-pkg.vel`、`tools/link-compiler.vel` | **可避免的债**：task-33 把 bootstrap/build/test/check 移入 Vela，去 PowerShell/MSVC |
| LLVM 绑定层 | rustc 的 LLVM 绑定/包装 | `runtime/vela_llvm_shim.c/.h`（C，102 个声明，3,925 行）；`compiler/src/llvm_shim.vel` 由 C 头生成 | **目标是可避免**：Vela 已有 typed raw pointers 与 `unsafe extern c`，task-32 迁入 Vela 并删除 C 源；若证明某最小 ABI 无法消除，才作为清单化例外按 P0 门禁审查 |

结论：完全自举的标准不是“消灭一切外部依赖”，而是——**Vela 语义与构建逻辑由 Vela
实现；外部只留下不可避免的 LLVM/OS ABI；引导只有最小可复现的 stage0 seed；
任何剩余非 Vela 文件都在清单里并带验收标准。** 不能因为 LLVM 不可避免，就默认
自研 C runtime、LLVM-C shim C、PowerShell 编排或 MSVC `cl` 也应当保留。

## 3. 已完成清单（`12f0a00`，有证据）

| 项目 | 事实 | 证据 |
|---|---|---|
| 编译器由 Vela 实现 | `compiler/src/*.vel` 共 13 个文件：lexer、parser、generics、resolver、checker、interpreter、type_info、llvm_backend、llvm_shim、driver、dump、state、pkgctx；LLVM 是唯一原生后端；旧生成 C 编译器 `compiler/bootstrap/vela.c`（1,932,946 字节 / 29,851 行）与 old-emitter→C 引导路径已删除 | `compiler/src/`、`RUNTIME_SELFHOST.zh-CN.md` |
| 运行期语义迁入 LLVM 生成码 | 内存/指针/主机参数/文件/进程/arena/runtime 句柄表/OS 并发/async 执行器等 helper 由 LLVM 后端生成 `vl$*`；C 运行时导出面为 **0 个 `vela_llvm_*` + 0 个 raw `vela_*` = 0** | `RUNTIME_SELFHOST.zh-CN.md`、`compiler/src/llvm_backend.vel` |
| 运行期 C 文件删除 | `runtime/vela_runtime.h`（37 行）与 `runtime/vela_llvm_runtime.c`（46 行注释空占位）已删除；链接器不再接收 runtime object；`runtime/` 只剩 LLVM-C shim C | `12f0a00` 提交、`runtime/` |
| 只剩 shim C | `runtime/vela_llvm_shim.c`（3,162 行，109,572 字节）+ `runtime/vela_llvm_shim.h`（763 行，44,016 字节）= 3,925 行；102 个 `vshim_*` 声明；不实现 Vela 语言语义 | `runtime/`、`tools/gen-shim-decls.ps1` |
| C/C++ benchmark 源删除 | `benchmarks/matmul.cpp`、`benchmarks/sieve.cpp` 与旧 benchmark `.ps1`（`run.ps1`、`analyze-results.ps1`）已删除；`benchmarks/` 只剩 Vela 源与历史原始结果 | `git ls-files benchmarks` |
| 构建与测试数据 | LLVM IR fixpoint **49,987,412 bytes identical**；完整测试 **460 passed / 0 failed**（460 checks，868 captures，含 `selfhost_fixpoint`）；`checkrepo` ok，1011 tracked files；编译器临时 scratch 已移到仓内 `build/tmp`、`tests/.work/tmp` | build/test 输出、`RUNTIME_SELFHOST.zh-CN.md`、`12f0a00` |
| Seed | `compiler/bootstrap/vela-seed.exe.gz`：LLVM 后端从 Vela 源码生成的原生编译器，gzip 压缩，2,510,943 字节；SHA-256 `48CD060BE327FB574914DE666B6E89B121A6BE10A9D7E1EBBBF3A6056E3E6D8C`；不是 C 生成物；运行时依赖外部 `LLVM-C.dll` | `compiler/bootstrap/`、`tools/build.ps1`、本文件第 7 节 |
| Vela 侧已有工具 | 测试运行器逻辑在 `tests/run_tests.vel`；包/工作区工具 `tools/vela-pkg.vel`（2,469 行）；编译器链接工具 `tools/link-compiler.vel`（178 行）；`compiler/src/llvm_shim.vel` 是 Vela 侧声明（126 行） | `tools/`、`tests/` |
| 文档同步 | 本次更新路线图、特性缺口矩阵并新增本收口文档 | `docs/ROADMAP*.md`、`docs/FEATURE_GAP_MATRIX.zh-CN.md`、本文件 |

“C 运行时语义/导出清零”是上表唯一可称为“运行时去 C”完成的结论；它不等于仓库
零 C 文件，也不等于完全自举。

## 4. 未完成清单（`12f0a00` 之后仍待完成）

- **task-32 shim-dev（in_progress，team/shim，base `12f0a00`）**：LLVM-C shim
  C→Vela。把 `runtime/vela_llvm_shim.c/.h`（3,925 行、102 个声明）用 typed raw
  pointers / `unsafe extern c` 迁入 Vela，删除 C shim/头，若可行删除
  `gen-shim-decls.ps1` 依赖；目标是仓库没有 C/C++ 源（真正不可避免的最小 ABI 需
  单独列清单）。验收：fixpoint、完整 460/0（868 captures）不劣化、checkrepo、
  seed 同步、报告精确剩余 C/C++ 文件。
- **task-33 bootstrap-dev（in_progress，team/bootstrap，base `12f0a00`）**：
  Vela-native bootstrap/build/test/check 工具；去 PowerShell/MSVC `cl.exe` 与
  `vcvars`，用 Windows SDK/UCRT + `lld-link` 显式 `/libpath`；seed 最小可复现。
  验收：干净检出可由 Vela 工具构建/测试/检查，fixpoint、460/0、checkrepo、seed
  hash/大小记录、剩余外部依赖清单。
- **task-34 layout-dev（in_progress，team/layout，base `12f0a00`）**：Rust 风格项目/
  包目录结构对齐——仓库 `benchmarks/`→`benches/`，标准 `src/`、`tests/`、
  `examples/`、`benches/` 脚手架与夹具/golden/路径文档同步；**保留 Vela 自有包
  管理器与清单格式**（`vela-pkg`、`vela.pkg`、`vela.lock`、`[dependency.<name>]`），
  不是克隆其他语言的包管理器。`12f0a00` 尚未迁移（仍为 `benchmarks/`、`vela.pkg`、
  workspace fixture `packages/`）；PACKAGES/README/ARCHITECTURE 路径由 layout-dev
  更新，lead 最终同步。
- **task-35 docs-dev（in_progress）**：本次文档重制（ROADMAP 中英、FEATURE_GAP
  状态基线/队伍节、本文件）；不预写尚未合并的布局/工具链变更。
- **task-25 ref2-dev（暂停）**：安全 `&T`/`&mut T` 借用引用、NLL/生命周期、跨调用/
  返回/字段/数组的别名约束；自举主线完成后重启。raw pointers 不算安全引用。
- **task-19（pending，backlog）**：编译速度目标（对标 Rust 100×）——先立可复现
  基准矩阵与阶段剖析，再做增量/并行/流水线等真实架构改进；不占自举主线。
- **task-15（pending，backlog）**：内建函数表清理、错误/诊断统一、语法补全
  （default/keyword/varargs/splat、推导式、装饰器/上下文管理器、typed
  parallel-for 等）。
- **P2 其余项（未开始）**：async 方法/async lambda、Send/Sync、M:N 调度、标准库
  成熟度、跨平台（当前 OS 层 Windows-only）、性能与编译速度的完整测量；详见
  ROADMAP P2。

## 5. 剩余非 Vela 文件与依赖逐项说明

### 5.1 仓库内文件

总数（`12f0a00`）：**2 个 C 文件 + 5 个 PowerShell 文件 + 1 个预编译 seed**。
C shim 合计 3,925 行 / 153,588 字节；PowerShell 合计 906 行 / 41,594 字节。

| 文件 | 现状与职责 | 12f0a00 为什么还在 | 验收 / 替代 | 任务 |
|---|---|---|---|---|
| `runtime/vela_llvm_shim.c` | 3,162 行 / 109,572 字节；LLVM-C ABI 薄绑定与编译器调用适配：模块/类型/值/块/签名/参数表、错误消息、目标文件写出等；不实现 Vela 语言语义 | 编译器通过它调用 libLLVM；目前用 MSVC `cl` 编译成 `build/vela_llvm_shim.obj` 链接进编译器 | 迁入 Vela（typed raw pointers + `unsafe extern c`），删除本文件；若某最小 ABI 无法消除，逐项列理由与验收，不得静默保留 | task-32 |
| `runtime/vela_llvm_shim.h` | 763 行 / 44,016 字节；102 个 `vshim_*` 声明、`vela_str` 两字段布局与 ABI 说明；`gen-shim-decls.ps1` 的输入 | 与 shim.c 成对；`compiler/src/llvm_shim.vel` 由此生成 | 随 shim.c 删除或缩到最小例外；不再作为脚本生成源 | task-32 |
| `compiler/bootstrap/vela-seed.exe.gz` | 2,510,943 字节；gzip 压缩的原生引导编译器；SHA-256 见 §3；唯一 tracked 二进制；构建时解压为 `build/vela.exe` | 冷启动 stage0；由 LLVM 后端从 Vela 源码生成；动态依赖外部 `LLVM-C.dll` | **保留为唯一 stage0**（不是清零目标）；task-33 要求最小化、文档化、可复现并记录 size/SHA-256；不得再出现第二个引导二进制 | task-33 |
| `tools/build.ps1` | 292 行 / 13,133 字节；编排：`cl` 编译 shim、解压 seed、`link-compiler`、两代构建与 IR fixpoint、可选 `-RegenerateSeed`、调用测试 | 构建/引导逻辑尚未迁入 Vela；依赖 `vcvars64`/MSVC `cl`、LLVM `lld-link`/`LLVM-C`、PowerShell | 由 Vela-native build/bootstrap 工具替代；P0.1 后不再编译 shim C，不再依赖 MSVC `cl`/`vcvars`；fixpoint/seed/测试仍绿 | task-33（+32） |
| `tools/check-repository.ps1` | 76 行 / 3,169 字节；仓库卫生门禁：禁止 tracked 构建产物/二进制（seed 例外）、必需目录、文件大小、未忽略大文件 | 尚未 Vela 化 | Vela check 工具实现等价门禁；输出 tracked files 与 `RESULT: ok/fail`；seed 仍是唯一二进制例外 | task-33 |
| `tools/fetch-llvm.ps1` | 188 行 / 8,810 字节；下载/解压固定版本 LLVM 23.1.1（`LLVM-C.dll`、`lld-link`、头文件、`LLVM-C.lib`） | 开发环境准备脚本；LLVM 仍是不可避免的外部后端 | Vela 工具或明确文档化的前置步骤替代；固定版本并校验；不得保留无记录的下载路径 | task-33 |
| `tools/gen-shim-decls.ps1` | 246 行 / 12,474 字节；从 C 头生成并校验 `compiler/src/llvm_shim.vel`（102 个声明） | 与 shim C 头耦合 | 随 shim C 删除；Vela 侧声明改为直接维护或不再需要生成步骤 | task-32/33 |
| `tests/run.ps1` | 104 行 / 4,008 字节；测试包装器：准备 `VELA_SELF`、scratch/TEMP，构建并运行 `tests/run_tests.vel`，支持 `-Fast`/`-Filter`/`-UpdateDigests`/`-Quiet` | 测试逻辑已在 Vela（`tests/run_tests.vel`），但入口与环境准备仍用 PowerShell | Vela-native test 工具承接入口与环境准备；保留等价开关和输出；测试本体保持 Vela | task-33 |

说明：

- `compiler/src/llvm_shim.vel` 是 Vela 源（126 行、102 个声明），不是 C 文件，但由
  `gen-shim-decls.ps1` 从 C 头生成；task-32/33 迁移 shim 后应改为 Vela 直接维护或
  移除该生成步骤。
- `tools/link-compiler.vel`（178 行）与 `tools/vela-pkg.vel`（2,469 行）已经是 Vela；
  `tests/run_tests.vel` 也是 Vela。它们不算“非 Vela 文件”，但当前“拼接 compiler/src
  成单个源文件”的自定义链接方式仍由 PowerShell 编排，属于 task-33/34 的工具链/
  布局收口范围。
- `tests/fixtures/pkg/**` 中的 `vela.pkg`、`vela.lock`、`packages/` 是 Vela 包管理器
  的数据/夹具，不是代码；布局迁移由 task-34 负责。

### 5.2 外部依赖（不在仓库中，但构建/运行需要）

| 依赖 | 用途 | 判断与验收 |
|---|---|---|
| LLVM 23.1.1：`LLVM-C.dll`、`LLVM-C.lib`、`lld-link.exe`、`llvm-c` 头文件 | 编译器进程内 libLLVM 代码生成；链接器；LLVM-C 绑定 | 不可避免的 codegen/linker 后端。固定版本并记录；不得把 LLVM 代码生成逻辑搬回自研运行时 |
| MSVC `cl.exe` + `vcvars64` | 当前编译 `vela_llvm_shim.c`；提供/定位部分链接库 | P0.1 删除 shim C 后不再需要 `cl`；task-33 改用 SDK/UCRT 库 + `lld-link /libpath`；验收时明确报告是否仍需要 MSVC |
| Windows SDK / UCRT 库（如 `libcmt.lib` 等） | 链接系统 ABI/CRT | 不可避免的平台链接库；只作为系统库，不承载 Vela 语义 |
| Windows OS API（Win32 线程、SRWLOCK/条件变量、TLS、文件、进程、Winsock 等） | 运行期 helper 的 OS 边界 | 不可避免的平台边界；当前实现 Windows-only，跨平台抽象在 P2.5 |
| PowerShell | 驱动构建/测试/检查/LLVM 获取 | task-33 移除，或缩为最小文档化 stage0 包装 |
| `LLVM-C.dll` 的部署 | 构建脚本把它复制到 `build/` 供 seed/编译器加载 | 外部运行时依赖需在文档中写清；seed 不随包 LLVM |

## 6. 分阶段验收

### Stage 0 — `12f0a00` 基线（已达成，2026-12-28）

- C 运行时导出 **0**；`runtime/vela_runtime.h`、`runtime/vela_llvm_runtime.c` 已删；
  链接不带 runtime object；`runtime/` 只有 LLVM-C shim C。
- LLVM IR fixpoint：**49,987,412 bytes identical**。
- 完整测试：**460 passed / 0 failed**（460 checks，868 captures，含
  `selfhost_fixpoint`）。
- seed：2,510,943 字节；SHA-256
  `48CD060BE327FB574914DE666B6E89B121A6BE10A9D7E1EBBBF3A6056E3E6D8C`。
- `checkrepo` ok；1011 tracked files（`12f0a00`；加入本文档后为 1012，属预期差异，以
  实际 `checkrepo` 输出为准）。
- C++ benchmark 源与旧 benchmark `.ps1` 已删。
- 该阶段只证明“C 运行时语义/导出清零”，**不证明**零 C 文件、Vela 工具链、最小
  可复现 seed 或完全自举。

### Stage 1 — LLVM-C shim → Vela（task-32 验收）

- `runtime/vela_llvm_shim.c/.h` 删除；若确有不可避免的最小 ABI 例外，则逐文件列出
  理由、大小与验收，不能算作已删除。
- 仓库没有实现 Vela 运行期/工具链语义的 C/C++ 源；`gen-shim-decls` 的 C 头依赖
  消失（或只剩文档化例外）。
- 编译器可构建、可运行；IR fixpoint 逐字节一致；完整套件 ≥460 passed / 0 failed
  （868 captures，或更多且无回退）；`checkrepo` ok。
- seed 重新生成并记录大小/SHA-256；文档同步。
- 最终报告精确的剩余 C/C++ 文件（目标为 0；例外必须有清单）。

### Stage 2 — Vela-native bootstrap/build/test/check 与最小 seed（task-33 验收）

- 干净检出 + 文档化 seed + 不可避免的 LLVM/SDK 依赖，即可用 **Vela 工具**完成
  bootstrap/build/test/check；正常流程不调用 PowerShell（或只剩最小文档化 stage0
  包装）；不依赖 MSVC `cl.exe`/`vcvars64`。
- 构建产出 fixpoint 逐字节一致；完整套件 ≥460 passed / 0 failed（868 captures 或
  更多且无回退）；Vela check 工具通过（等价于当前 `checkrepo` ok）。
- seed 最小可复现：只追踪一个引导二进制，内容只含引导编译器本身（不含 LLVM、
  预编译标准库缓存、测试产物或第二个编译器）；记录大小/SHA-256；按文档流程由上一代
  seed 重建下一代可重复，fixpoint 成立；二进制 hash 可复现的条件必须写明。
- 报告剩余外部依赖与任何例外。

### Stage 3 — Rust 风格目录结构对齐（task-34 验收，与自举并行）

- 仓库 `benchmarks/`→`benches/`；标准包脚手架使用 `src/`、`tests/`、`examples/`、
  `benches/`；夹具、manifest/golden 与路径文档同步。
- **保留 Vela 自有包管理器**（`vela-pkg`、`vela.pkg`、`vela.lock`、
  `[dependency.<name>]`），不克隆其他语言的包格式，不声称“布局已迁移”直到合并。
- 完整套件、fixpoint、`checkrepo` 全绿；剩余偏差列明。PACKAGES/README/
  ARCHITECTURE 的路径更新由 layout-dev 负责，lead 最终同步。

### Stage 4 — P2 语言/运行时/安全/并发/标准库/跨平台/性能（自举主线之后）

- 重启 task-25：安全 `&T`/`&mut T`、生命周期/NLL、别名约束、`Drop` 等；解释器与
  LLVM 双路径拒绝例通过；raw pointers 不冒充安全引用。
- async 方法/async lambda、Send/Sync、M:N 调度；标准库成熟度；跨平台 OS 抽象。
- 按 ROADMAP 测量协议报告运行时/并发/编译速度原始数据；100× 目标只在同口径测量
  成立时宣称；性能对照源在 `benches/` 下恢复/补充后才有当前树结论。

### 最终门槛（什么时候可以写“完全自举收口完成”）

Stage 0、Stage 1、Stage 2 全部通过，且本文件、ROADMAP、FEATURE_GAP_MATRIX 中的数据
与剩余清单同步更新。只有到那时，文档才可写“完全自举收口完成”；即便如此，仍应
写明 LLVM/OS ABI 与 stage0 seed 是不可避免的外部边界。

## 7. 复核口径（当前命令与数据）

当前（`12f0a00`）的复核入口仍是 PowerShell；task-33 落地后以 Vela 工具命令为准，
并同步更新本节。

```powershell
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Quiet
powershell -ExecutionPolicy Bypass -File tests\run.ps1
powershell -ExecutionPolicy Bypass -File tools\check-repository.ps1
Get-FileHash compiler\bootstrap\vela-seed.exe.gz -Algorithm SHA256
```

预期（`12f0a00`，已由 task-31/lead 验证）：

- 构建：`LLVM IR fixpoint (49987412 bytes identical)`，`RESULT: ok`；
- 测试：`460 passed / 0 failed`（460 checks，868 captures，含 `selfhost_fixpoint`）；
- 仓库：`check-repository: 1011 tracked files ...`，`RESULT: ok`（`12f0a00`；本文件入库
  后为 1012 tracked files，其余门禁不变）；
- seed hash：
  `48CD060BE327FB574914DE666B6E89B121A6BE10A9D7E1EBBBF3A6056E3E6D8C`。

数据会随 task-32/33/34 合并而变化；变化后必须同步本文件、ROADMAP 与
FEATURE_GAP_MATRIX 的基线 commit、数值与 hash，不能沿用旧数字。

## 8. 文档纪律

- 每次自举/布局切片合并后同步：基线 commit、fixpoint、测试数/captures、seed 大小与
  SHA-256、tracked files、剩余非 Vela 清单与任务状态。
- 不把进行中写成完成；不把 shim/seed/PowerShell/MSVC 说成已清除；不把 task-34 的
  目录迁移写成已迁移。
- 明确区分：**基线实测 / 进行中 / 目标 / 未测量**。引用原始证据
  （`RUNTIME_SELFHOST.zh-CN.md`、`PERFORMANCE_SAFETY_BASELINE.md`、
  `PERFORMANCE_ARENA_BASELINE.md` 等）与确切 commit。
