# Vela 完全自举收口：定义、验收与剩余边界

状态基线：main `2d84e00`（2026-12-29）。**P0 完全自举收口已完成并合并**
（task-32/33/34/35 均已 completed/merged），task-37 已合并（stdlib sys 边界，
`765ebc9`），task-36 Phase 1/2/3a 在 `592cf6a`、Phase 3b + 检查器一致性修复 +
vela-pkg 数组参数修正在 `2d84e00` 已合并。一句话结论：仓库没有 C/C++ 跟踪源，
`runtime/` 已删除，LLVM-C 桥是 Vela，bootstrap/build/test/check 逻辑在 Vela 工具中，
PowerShell 只剩最小 stage0 包装与 gzip 编解码，引导 seed 是唯一入库二进制且可复现。
**但这不是“无外部 ABI、无 seed、无脚本”的完全自举**：FFI 设计、PowerShell seed
编解码、MSVC/UCRT 库目录、预编译 seed stage0、Windows-only/LLVM-C ABI 仍是明确
剩余债；task-36 仍 **in_progress**：Phase 1–3b 已合入，剩余大模块/SCC 簇、共享
VM/表/全局状态、import/pub 词法近似、`VM`/`Ctx`/`LG` 字段全 `pub`、无
`pub(package)`、typed llvm-sys ABI、std/tools 包化、增量/并行编译等见 §4。

关联文档：[ROADMAP.zh-CN.md](ROADMAP.zh-CN.md) ·
[FEATURE_GAP_MATRIX.zh-CN.md](FEATURE_GAP_MATRIX.zh-CN.md) ·
[RUNTIME_SELFHOST.zh-CN.md](RUNTIME_SELFHOST.zh-CN.md) ·
[ARCHITECTURE.zh-CN.md](ARCHITECTURE.zh-CN.md) ·
[PACKAGES.zh-CN.md](PACKAGES.zh-CN.md) ·
[FFI_BOUNDARY.zh-CN.md](FFI_BOUNDARY.zh-CN.md)

## 1. 严格定义（P0 采用的口径）

“完全自举收口”指以下条件同时成立：

1. **语言实现自举**：词法、语法、模块、泛型、类型检查、解释器、LLVM IR 生成与
   驱动来自 `compiler/pkgs/*/src/*.vel`（Vela，8 个包、38 个模块）；没有用 C/C++ 或其他语言实现的 Vela
   编译器，也没有旧 C 代码生成器路径。
2. **运行期语义自举**：边界检查、算术/溢出、字符串/文本、集合、错误、arena/内存
   策略、文件/进程 IO、OS 并发、runtime 句柄表与 async/Promise 执行器语义由 Vela
   源码或 Vela 编译器生成的 LLVM IR（`vl$*` helper）承担；不存在实现这些语义的
   自研 C runtime。
3. **工具链自举**：bootstrap、build、test、check 逻辑由 Vela 工具实现并由 seed
   运行；PowerShell 只保留最小、文档化的 stage0 启动器、gzip 编解码和薄包装
   （`fetch-llvm.ps1` 为可选助手）；正常构建/链接不依赖 `cl.exe`/`vcvars64`。
4. **引导最小且可复现**：仓库只追踪一个预编译引导编译器（seed），它是冷启动
   stage0，不是生产后端或 C 生成物；大小、SHA-256、来源与重建方法有记录；按文档
   流程重建下一代时 IR 不动点成立，且 seed 可复现。
5. **剩余非 Vela 边界最小且有清单**：剩余 PowerShell、seed、外部 LLVM/OS ABI 与
   FFI 债逐项列出职责、原因与验收；不得把外部依赖或 FFI 债说成已清除/已成熟。
6. **门禁可复核**：IR 不动点、完整测试、`checkrepo` 与 seed 记录可重复；文档
   数字与命令一致。

目录布局对齐（P1）是并行的独立目标，不与自举是否成立混淆；它在 task-34 中完成。

口径说明：最终树仍有 4 个必需 PowerShell 脚本（stage0 启动器、gzip 编解码、2 个薄
包装）加 1 个可选下载器；它们不承载构建/测试/检查逻辑，因此按本定义计入“最小
stage0/包装”，但**不是零 PowerShell**。若验收要求“零脚本”，该要求尚未满足，按
§4/§5 的剩余债继续跟踪。

### 1.1 不等于什么

- “C/C++ 跟踪源为 0” ≠ “没有外部 ABI”：LLVM-C 与 OS ABI 仍是外部边界。
- “LLVM-C shim C 已删除、桥是 Vela” ≠ “FFI 设计完成”：编译器侧 130 个 extern
  （123 个 LLVM-C + 7 个 `vela_*` 原始内存 helper；`llvm_c.vel` + `llvm_c_*`
  薄包装；driver 另有 `_exit` 1 个）与 x64 int 指针桥、显式 state handle
  仍是 task-36 的 FFI 边界重设计对象；标准库的 47 个 OS/C extern 已由 task-37
  （合并 `765ebc9`）收口到 `library/std/src/sys/windows.vel`，业务模块经
  `std.sys` 安全门面调用，但这也不等于 FFI 已成熟（见 `FFI_SYS_BOUNDARY.zh-CN.md`）。
- “PowerShell 不再承载构建/测试逻辑” ≠ “PowerShell 已清零”：stage0 启动器、
  gzip 编解码与薄包装仍被需要。
- “seed 可复现” ≠ “seed 可省略或不再是预编译二进制”：seed 仍是唯一 stage0。
- “P0 收口完成” ≠ “P2 语言/安全/并发/标准库/跨平台/性能目标完成”。
- “LLVM 依赖不可避免” ≠ “保留任意 C 工具或散落 extern 合理”；不可避免性必须
  逐项证明并收窄。

## 2. 类比 Rust stage0 与 LLVM：哪些依赖不可避免

Rust 的自举同样不是零外部依赖：bootstrap 需要预编译的 stage0 编译器
（stage0 → stage1 → stage2 逐级构建并比较）；rustc 以 LLVM 为代码生成后端
（通过 LLVM 绑定/包装调用）；最终产物依赖系统链接器、libc 与 OS 接口；部分平台
底层与编译器内建由 C、汇编或 LLVM 提供。Vela 的对应关系（`6d0c60b`）：

| 依赖 | Rust 的对应 | Vela 当前 | 判断 |
|---|---|---|---|
| 代码生成后端与链接器 | LLVM 后端；系统链接器 | libLLVM（`LLVM-C.dll`/`LLVM-C.lib`）、`lld-link`、LLVM-C 头；LLVM 23.1.1 | **不可避免的外部后端/链接器依赖**；固定版本并隔离 |
| 系统 ABI 与链接库 | libc/OS 调用、平台库；std 的平台特定底层 | UCRT/Win32（线程、锁、条件变量、文件、Winsock、TLS 等）；MSVC/UCRT 库目录（`libcmt.lib` 等）仍是链接输入 | **不可避免的平台边界**；只做参数转交，不实现语言语义；跨平台见 P2.5 |
| stage0 引导 | 预编译 stage0 编译器 | 预编译 `compiler/bootstrap/vela-seed.exe.gz`（2,564,457 字节，可复现） | **不可避免的冷启动二进制**；已最小化到单一 tracked 资产、有 hash、可复现；仍是预编译 stage0 |
| 构建/测试驱动 | Rust 实现的 bootstrap/build 工具 | **已 Vela 化**：`tools/build.vel` 668 行、`tools/check-repository.vel` 438 行、`tests/run_tests.vel` 932 行；`tools/vela-pkg.vel` 2,490 行；`tools/link-compiler.vel` 已删除 | 工具逻辑已自举；PowerShell 只剩 stage0/编解码/薄包装（见 §5.1） |
| LLVM 绑定层 | rustc 的 LLVM 绑定/包装 | 独立包 `compiler/pkgs/llvm_shim`（3 个模块：`llvm_c.vel` 130 个 `unsafe extern c def`（123 个 LLVM-C + 7 个 `vela_*` 原始内存 helper）+ 130 个 `llvm_c_*` 薄包装；`llvm_shim.vel` 1,793 行 + `shim_helpers.vel` 1,654 行；92 个 `unsafe def vshim_*`，87 个 `pub` 被使用；driver 另有 `_exit` 1 个）；指针/handle 以 `int` 按 x64 ABI 承载 | **已隔离为 llvm-sys 包**；x64 int 指针桥、显式 `sh` 状态句柄、无 typed 能力封装仍是明确债（COMPILER_ARCHITECTURE §2.5） |
| 标准库外部调用 | 平台库/系统调用封装 | task-37（合并 `765ebc9`）：47 个 `unsafe extern c def` 全部集中在 `library/std/src/sys/windows.vel`（唯一原始 ABI 文件，声明私有 + `pub unsafe def win_*` bridge）；`sys/mod.vel` 是安全、typed 的 PAL 门面；`net`/`mem`/`sync`/`thread`/`fs` 业务模块 0 extern、无 unsafe；`net`/`sync`/`thread` 公开句柄为 typed handle，`std.mem` 仍是 raw-address 底层，channel 句柄仍是 `int` 堆 token | **已收口为 std.sys 模块层**；不是独立 `vela.pkg` 包、平台仍只有 Windows、能力仍是词法 `unsafe` 加人工契约（见 `docs/FFI_SYS_BOUNDARY.zh-CN.md`） |

结论：完全自举的标准不是“消灭一切外部依赖”，而是——**Vela 语义与构建逻辑由 Vela
实现；外部只留下不可避免的 LLVM/OS ABI；引导只有最小可复现的 stage0 seed；任何
剩余非 Vela 文件与 FFI 债都在清单里并带验收标准。** 因为 LLVM/OS 不可避免，不能
顺势把散落 extern、x64 int 指针桥、PowerShell stage0 或 MSVC 库目录视为“已解决”。

## 3. 已完成清单（`6d0c60b`，有证据）

| 项目 | 事实 | 证据 |
|---|---|---|
| 编译器由 Vela 实现 | `compiler/vela.pkg` workspace，8 个包、38 个模块（`compiler/pkgs/<pkg>/src/*.vel`，45,373 行（非空 43,765）；llvm_backend 11、sema 6、interp 4、syntax 3、llvm_shim 3、driver 4、core 5、lexer 2）；真实 file=module、`pub`、`from ... import ...`；LLVM 是唯一原生后端；旧生成 C 编译器 `vela.c` 与 old-emitter→C 路径早已删除 | `compiler/pkgs/`、`docs/COMPILER_ARCHITECTURE.zh-CN.md` |
| 运行期语义与 C 运行时清零 | 运行期 helper 由 LLVM 后端生成 `vl$*`；C 运行时导出 **0**（0 个 `vela_llvm_*` + 0 个 raw `vela_*`）；`runtime/vela_runtime.h`、`runtime/vela_llvm_runtime.c` 已删，链接不带 runtime object | `RUNTIME_SELFHOST.zh-CN.md`、`6d0c60b` |
| C/C++ 源与 `runtime/` 清除 | **C/C++ 跟踪文件 0**；`runtime/vela_llvm_shim.c`（3,162 行 / 109,572 字节）与 `runtime/vela_llvm_shim.h`（763 行 / 44,016 字节）合计 3,925 行 / 153,588 字节已删除；`runtime/` 目录消失；`tools/gen-shim-decls.ps1`（246 行 / 12,474 字节）已删除 | `6dee340`、`git ls-files` |
| LLVM-C 桥迁入 Vela | 独立包 `compiler/pkgs/llvm_shim`（3 模块：`llvm_shim.vel` 1,793 行、`shim_helpers.vel` 1,654 行、`llvm_c.vel` 661 行）：`llvm_c.vel` 集中 **130 个 `unsafe extern c def`**（123 个 LLVM-C + 7 个 `vela_*` 原始内存 helper）+ 130 个 `llvm_c_*` 薄包装；92 个 Vela `unsafe def vshim_*`（87 个 `pub`）；driver 另有 1 个 `_exit` extern。句柄表/校验/64 MiB 缓冲/IR/对象输出均 Vela；x64 ABI 下指针/handle 以 `int` 承载（int-pointer bridge，明确债）。`llvm_backend` 只通过 `llvm_shim` 使用 LLVM-C | `RUNTIME_SELFHOST.zh-CN.md`、`compiler/pkgs/llvm_shim/` |
| Vela-native 工具 | `tools/build.vel` 668 行（构建、workspace check、fixpoint、seed 重打包、包构建冒烟、测试驱动；含 `-Dev` 单代开发快路径）；`tools/check-repository.vel` 438 行（含模块行数棘轮）；`tests/run_tests.vel` 932 行；`tools/vela-pkg.vel` 2,490 行；`tools/link-compiler.vel` 已删除 | `tools/`、`tests/` |
| PowerShell 缩小 | 仅剩：`tools/build.ps1` 52 行（stage0 启动器）、`tools/seed.ps1` 38 行（gzip 编解码）、`tests/run.ps1` 26 行、`tools/check-repository.ps1` 37 行；`tools/fetch-llvm.ps1` 193 行可选。无 PowerShell 构建/测试/检查逻辑 | `tools/`、`tests/run.ps1` |
| 无 `cl.exe`/`vcvars` 的构建/链接 | 构建与链接路径不调用 C 编译器、不调用 `vcvars64.bat`/`cl.exe`；MSVC/UCRT 库目录仍是链接输入（`libcmt.lib` 等） | `tools/build.vel`、`compiler/bootstrap/README.md` |
| 单一可复现 seed | `compiler/bootstrap/vela-seed.exe.gz` 2,564,457 字节，SHA-256 `397823F3CD84DCCE877DAA82BAEA6C0D1F34AA5D64D08DB85CBCDF3BD72AE502`；解压 `build/vela.exe` 7,933,440 字节，SHA-256 `CF9F1F5C95154726B78658EAEB11BF7018CF95FD8D5F508873B7563A2FEB27ED`；唯一 tracked 二进制；确定性 gzip（`tools/seed.ps1`）+ `/brepro`；由已验证 stage2 重打包并做 inflate 往返哈希核对 | `compiler/bootstrap/README.md` |
| 构建与测试数据 | LLVM IR fixpoint **51,378,068 bytes identical**（Phase 3b + 检查器一致性修复 + vela-pkg 数组参数修正）；完整测试 **462 passed / 0 failed**（462 checks，870 captures，含 `selfhost_fixpoint`）；`checkrepo` ok（1,056 tracked files） | 本次复核 |
| 目录布局 | Rust 风格（task-34，合并 `db1ea07`）：仓库 `benchmarks/`→`benches/`；`vela new` 脚手架 `src/`、`tests/`、`examples/`、`benches/`；PACKAGES/README/ARCHITECTURE 路径已同步；**保留 Vela 自有包管理器**（`vela-pkg`、`vela.pkg`、`vela.lock`、`[dependency.<name>]`）；workspace fixture 仍用 `packages/` | `db1ea07`、`6d0c60b`、`PACKAGES.zh-CN.md` |
| 基准 | `benches/` 只有 Vela 源与 `benches/results/` 历史原始结果；C++ 对照源与旧 benchmark `.ps1` 此前已删除 | `git ls-files benches` |
| 文档 | task-35 已合入（`56b08ac`）；本次按 `6d0c60b` 最终事实同步 ROADMAP 中英、FEATURE_GAP_MATRIX 与本文件 | 本分支提交 |

## 4. 未完成 / 剩余债与下一步

### 4.1 task-36（arch-dev；Phase 1–3b 已合入，整体仍 in_progress；剩余见 COMPILER_ARCHITECTURE）

- **已合入（Phase 1–3b）**：`compiler/src` 的 13 个扁平文件（44,267 行、
  0 import、0 pub）变为真实模块树并收敛为 `compiler/vela.pkg` workspace（8 个包：
  `core`、`lexer`、`syntax`、`sema`、`interp`、`llvm_shim`、`llvm_backend`、
  `driver`；**38 个模块、45,373 行（非空 43,765）**，`compiler/vela.lock` 提交）。
  `tools/link-compiler.vel` 与 `build/compiler.vel` 已删除；模块间是显式
  `from ... import ...`、最小 `pub`，包清单只声明实际直接依赖，包级 DAG 无环；
  `llvm_backend` 不再反向依赖 `interp`/`resolver`/`driver`。构建经 `vela-pkg` 的
  `--pkg-context`（check、self-compile、fixpoint、晋升、包构建 `--out` 冒烟）；
  `pkg_owner` 改为分隔符无关（修复 `/` 与 `\` 路径拼写导致的 "outside every
  loaded package"）。`check-repository` 新增 `compiler/pkgs` 布局门禁与模块行数
  棘轮。`llvm_backend` 拆为 11 模块、`sema` 6、`interp` 4、`syntax` 3、
  `llvm_shim` 3、`driver` 4、`core` 5、`lexer` 2；检查器类型一致性修复（typed
  handle 不再被 `int` 冒充、async 调用返回 Future、`*mut T → *const T`、extern
  诊断保留）与 `vela-pkg` 数组缓冲 128→512 修正已并入 `2d84e00`。
- **已做的 FFI 分层**：LLVM-C 桥独立为 `llvm_shim` 包（`llvm_c.vel` 集中 130 个
  `unsafe extern c def`：123 个 LLVM-C + 7 个 `vela_*` 原始内存 helper；各配一个
  `llvm_c_*` 薄包装；另有 92 个 `unsafe def vshim_*`，87 个 `pub`）= llvm-sys 层；
  `driver` 仅 `_exit` 一个 extern。std 的 47 个 OS/C extern 已由 task-37（合并
  `765ebc9`）收口到 `library/std/src/sys/windows.vel` 与安全门面 `std.sys`；
  业务模块 0 extern、无 unsafe；`net`/`sync`/`thread` 的句柄是 typed handle
  （`std.mem` 仍 raw-address、channel 仍是 `int` 堆 token）。`std.sys` 仍是 std
  模块而非独立包，平台仍只有 Windows。
- **仍开放**：`generics.vel` 2,125 与 `resolver.vel` 2,022 的拆分；
  `interp_exec.vel` 2,202、`lower_expr.vel` 2,163、`parse_grammar.vel` 2,072
  三个强连通簇需先重构相互递归形状才能降到 2,000 以下（checkrepo 过渡额度：
  `lower_expr`/`interp_exec` 2,300、`parse_grammar`/`generics` 2,200、`resolver`
  2,100）；共享 VM/表/全局状态重；模块间 `pub` 面变宽（`shim_helpers.vel` 119、
  `ir_builder.vel` 101、`interp_tables.vel` 77 个 `pub def` 等），`VM`/`Ctx`/`LG`
  字段全 `pub`，没有 `pub(package)`；import/pub 仍是词法级近似；`llvm_c.vel` 的
  extern 包装层只是绕过 "extern 不可跨模块导入"，不是 FFI 设计；std/tools 包化
  与根 workspace（Phase 4）；`pub`/import 精确化；增量/并行编译无；x64 int 指针
  ABI（typed `llvm-sys` 未做）与跨平台 ABI 未做。PowerShell stage0/编解码、
  MSVC/UCRT 库目录、预编译 seed stage0 仍是既有外部债务。

### 4.2 其他未完成项

- **task-25 ref2-dev（暂停但未完成，排 llvm-sys typed ABI 之后）**：完整内存/指针
  模型：安全 `&T`/`&mut T` 借用引用、NLL/生命周期、跨调用/返回/字段/数组的别名
  约束、`Drop`/部分移动、真正 non-null 引用；typed raw pointers 仅标量 pointee、
  无 provenance，越界/悬垂/双重释放仍 UB 且未检测；安全 `std.mem` 仍暴露裸
  `int` 地址；数组/`str`/`bytes` 切片视图缺失（只有 `str` 的 `s[a:b]`/`s[a:]`）。
  task-25 完成前不得声称比 Rust 安全或生产成熟。
- **task-38（开放）**：`std.sync`/`std.thread` 重做——RAII/作用域句柄、静态
  Send/Sync、泛型通道、typed thread spawn；当前 channel 仍是 `int` token，
  `Mutex`/`Condvar` 是 Copy typed handle 且公开 `to_word`/`from_word`（不安全），
  `std.thread` 仅 `(int) -> None` 单字入口、typed handle 无法跨线程。
- **task-39（开放）**：内存行为与 stdlib 审计——`std.encoding.base64_encode` 用
  f-string 反复拼接 O(n²)；Vela concat malloc 不释放，100KB→~9GB（已发生内存耗尽
  死机）；stdlib 线性构建审计。
- **task-40（开放，先出 docs 基线）**：完整语言设计基线——宏/注解/元编程/
  条件编译/`import *`/re-export/`pub(crate)`/模块接口/泛型 trait 完整形态/切片等。
- **task-19（进行中，未达 100×）**：`-Dev` 单代开发快路径已加入 `tools/build.vel`
  （163s vs 全量 ~5.5min；跳过 stage2 IR/fixpoint/seed 重打包/包构建冒烟；产物与
  已验证 `2d84e00` stage2 字节一致；**不是验收门禁**）；全量测试仍慢，并行测试/
  缓存/增量编译待做；对比 rustc 100× 无同口径基线、未测未达。
- **task-15（pending，backlog）**：内建函数表清理、错误/诊断统一、语法补全
  （default/keyword/varargs/splat、推导式、装饰器/上下文管理器、typed
  parallel-for 等）。
- **P2 其余项（未开始）**：async 方法/async lambda、Send/Sync、M:N 调度、标准库
  成熟度、跨平台、性能与编译速度的完整测量；详见 ROADMAP P2。

## 5. 剩余非 Vela 文件与依赖逐项说明

### 5.1 仓库内非 Vela 文件

`6d0c60b`：**C/C++ 文件 0**；**PowerShell 5 个**（4 个必需 + 1 个可选）；**预编译
seed 1 个**。PowerShell 合计约 346 行（52+38+26+37+193）。

| 文件 | 现状与职责 | 为什么还在 | 验收 / 替代 | 任务 |
|---|---|---|---|---|
| `tools/build.ps1` | 52 行；stage0 启动器：复制 `LLVM-C.dll` 到 `build/`、用 `seed.ps1` 解压 seed 为 `build/vela.exe`、用 seed 编译 `tools/build.vel` 为 `build/build.exe`、转发参数 | 干净检出在 Vela 工具可运行前需要解压/启动 stage0 | 保持最小 stage0；不得重新承载构建逻辑；若未来不需要，删除并同步文档 | task-33 已完成；残余 |
| `tools/seed.ps1` | 38 行；gzip 编解码（`inflate`/`pack`），使用 .NET `GZipStream`；`pack` 写无时间戳的确定性 gzip 头 | Vela 尚无 gzip 原语；它是规范 seed 编解码的一部分，保证 seed 可复现 | 固定规范与输出 hash；若 Vela 增加等价 gzip 或 seed 形态改变，替换/删除 | task-33 已完成；残余 |
| `tests/run.ps1` | 26 行；若缺 `build/build.exe` 先执行 `tools/build.ps1 -Quiet`，然后转发给 `build.exe -TestOnly` | 干净的测试入口包装；不含测试逻辑 | 只做转发；测试逻辑保持在 `tests/run_tests.vel` | task-33 已完成；残余 |
| `tools/check-repository.ps1` | 37 行；构建并运行 `tools/check-repository.vel`，转发 `-MaxMB` | 在 `build/vela.exe` 缺失时可先触发构建；卫生检查逻辑在 Vela | 保持薄包装；逻辑只在 `check-repository.vel` | task-33 已完成；残余 |
| `tools/fetch-llvm.ps1` | 193 行；下载/解压固定版本 LLVM 23.1.1（`LLVM-C.dll`、`lld-link`、头文件、`LLVM-C.lib`） | 可选开发环境准备脚本；LLVM 仍是不可避免的外部后端 | 可选助手；固定版本并校验；不得成为无记录的隐含下载路径 | task-33 已完成；残余/可选 |
| `compiler/bootstrap/vela-seed.exe.gz` | **2,564,457 字节**（SHA-256 `397823F3...`，解压 7,933,440 字节、SHA-256 `CF9F1F5C...`）；gzip 压缩的原生引导编译器；唯一 tracked 二进制 | 冷启动 stage0；由 LLVM 后端从 Vela 源码生成；运行时加载外部 `LLVM-C.dll` | **保留为唯一 stage0**；大小/hash/可复现流程记录在 `compiler/bootstrap/README.md`；由已验证 stage2 经 canonical codec 重打包，inflate 往返哈希一致、二次 pack 字节一致；不得再出现第二个引导二进制 | task-33 已完成；残余 |

说明：

- C/C++ 源已清零：`runtime/` 目录不存在；`vela_llvm_shim.c/.h` 已删除；
  `tools/gen-shim-decls.ps1` 已删除；`git ls-files` 无 `.c`/`.h`/`.cpp`。
- Vela 工具（不属于非 Vela 文件）：`tools/build.vel` 668 行、
  `tools/check-repository.vel` 438 行、`tests/run_tests.vel` 931 行、
  `tools/vela-pkg.vel` 2,490 行；`tools/link-compiler.vel` 已删除。
  `llvm_shim` 包 3 个模块：`llvm_c.vel`（130 个 `unsafe extern c def` + 130 个
  `llvm_c_*` 包装）、`llvm_shim.vel` 1,793 行、`shim_helpers.vel` 1,654 行。
  编译器最大模块：`interp_exec.vel` 2,202、`lower_expr.vel` 2,163、
  `parse_grammar.vel` 2,072、`generics.vel` 2,125、`resolver.vel` 2,022
  （其余 ≤ 2,000）。
- `tests/fixtures/pkg/**` 中的 `vela.pkg`、`vela.lock`、`packages/` 是 Vela 包
  管理器数据/夹具，不是其他语言代码；布局对齐后 workspace fixture 仍保留
  `packages/`（`members` 显式列出），不强制其他目录名。

### 5.2 外部依赖（不在仓库中，但构建/运行需要）

| 依赖 | 用途 | 判断与验收 |
|---|---|---|
| LLVM 23.1.1：`LLVM-C.dll`、`LLVM-C.lib`、`lld-link.exe`、`llvm-c` 头文件 | 编译器进程内 libLLVM 代码生成；链接器；LLVM-C 声明 | 不可避免的 codegen/linker 后端；固定版本并隔离；跨平台 ABI 属 P2.5 |
| MSVC/UCRT 库目录（如 `libcmt.lib` 等） | `lld-link` 链接系统库/CRT 的输入 | **仍需**；构建/链接路径不调用 `cl.exe`/`vcvars64`；只作为库输入；不得重新引入 `cl` 编译步骤 |
| Windows SDK / UCRT 库与 Win32 API（线程、SRWLOCK/条件变量、TLS、文件、进程、Winsock 等） | 运行期 helper 与平台层 | 当前 Windows-only；作为不可避免平台边界隔离；跨平台见 P2.5 |
| PowerShell（Windows PowerShell 5.1） | stage0 启动、gzip 编解码、薄包装/可选下载 | 现状所需；任务逻辑已 Vela 化；不是零脚本；删除/替代须同步 `build.ps1`/`seed.ps1` 等 |
| `LLVM-C.dll` 的部署 | 构建脚本复制到 `build/` 供 seed/编译器加载 | seed 不随包 LLVM；外部运行时依赖需在文档写清 |
| Visual Studio C++ 工具集目录 | 提供 MSVC/UCRT 库目录 | 只用库目录，不调用 C 编译器；仍是当前 Windows 工具链依赖 |

### 5.3 FFI/ABI 债（Vela 源，但设计未成熟）

- `compiler/pkgs/llvm_shim/src/llvm_c.vel`：**130 个 `unsafe extern c def` 声明**
  （123 个 LLVM-C + 7 个 `vela_*` 原始内存 helper；每个配一个 `pub unsafe def
  llvm_c_*` 薄包装，因为 Vela 不能跨模块 import extern 声明）；`llvm_shim.vel` +
  `shim_helpers.vel` 是 92 个 Vela `unsafe def vshim_*`（87 个 `pub`）；`driver`
  另有 1 个 `_exit` extern。指针/handle、C `char **` 输出参数按 x86-64 Windows C
  ABI 以 `int`（64 位寄存器）承载；C `int`/枚举以 `int`、`double` 以 `float`。
  进程状态块指针 `sh: int` 显式穿过每个操作。这是文件头写明的 ABI 契约，
  **不是成熟 FFI 设计**：无类型化能力/句柄、无跨平台 ABI 层、单线程/每进程一个
  shim state 的约束仍在。
- `library/std/src`（task-37，合并 `765ebc9`）：**47 个 `unsafe extern c def`
  全部集中在 `sys/windows.vel`**（唯一原始 ABI 文件，声明私有 + `pub unsafe def
  win_*` bridge）；`sys/mod.vel` 是安全、typed 的 PAL 门面；`net`/`mem`/`sync`/
  `thread`/`fs` 业务模块 0 extern、无 unsafe。平台仍只有 Windows；`sys` 是 std
  模块而非独立 `vela.pkg` 包；能力边界仍是词法 `unsafe` 加人工契约；逐符号审计
  见 `docs/FFI_SYS_BOUNDARY.zh-CN.md`。
- `benches/run_bench.vel` 仍自带 `find_vcvars()`/`vcvars64.bat` 查找（不在构建/
  链接路径；属基准工具自身的 Windows/MSVC 耦合），未计入 5 个 PowerShell 文件。
- OS 层当前仅 Windows x64；LLVM-C ABI 的 Windows x64 约定不能直接移植到其他
  平台，跨平台目标见 P2.5。

## 6. 分阶段验收

### Stage 0 — 历史基线 `12f0a00`（已达成，仅作历史）

- C 运行时导出 0；`runtime/vela_runtime.h` 与 `runtime/vela_llvm_runtime.c` 已删；
  `runtime/` 只剩 LLVM-C shim C（3,925 行）；5 个 PowerShell 脚本；seed 2,510,943
  字节；fixpoint 49,987,412；460/0（868 captures）；checkrepo ok；1011 tracked files。
- 该阶段只证明“C 运行时语义/导出清零”，不证明零 C 文件、Vela 工具链或完全自举。
  后续被 task-32/33 超越，保留为历史记录。

### Stage 1 — LLVM-C shim → Vela（task-32，completed/merged `6dee340`）

- `runtime/vela_llvm_shim.c/.h`（3,925 行 / 153,588 字节）删除，`runtime/` 目录
  删除；`tools/gen-shim-decls.ps1` 删除。
- 新 `compiler/src/llvm_shim.vel` 3,562 行 / 114,764 字节手写 Vela；131 个
  `unsafe extern c def` LLVM-C 入口；桥接/句柄/校验/缓冲全部 Vela；x64 int 指针桥
  记录为 FFI 债。
- 合并时 shim 树验证 fixpoint 51,027,175 bytes identical；**最终合并树**
  `6d0c60b` 为 **51,019,172**；460/0（868 captures）；checkrepo ok。
- 剩余：FFI 设计、跨平台 ABI（task-36/P2.5），不因 shim C 删除而宣称 FFI 成熟。

### Stage 2 — Vela-native 工具与可复现 seed（task-33，completed/merged `6d0c60b`）

- 构建/测试/检查逻辑在 Vela：`tools/build.vel` 650 行、
  `tools/check-repository.vel` 389 行、`tests/run_tests.vel` 892 行；PowerShell
  缩小为 `build.ps1` 52、`seed.ps1` 38、`run.ps1` 26、`check-repository.ps1` 37
  行，加可选 `fetch-llvm.ps1` 193 行。
- 构建/链接路径无 `cl.exe`/`vcvars`；MSVC/UCRT 库目录仍需作为链接输入。
- seed：2,551,645 字节，SHA-256 `307392C4...`；解压 `build/vela.exe` 7,907,328
  字节，SHA-256 `B34B2A14...`；确定性 gzip + `/brepro`，`-RegenerateSeed` 可复现
  （`compiler/bootstrap/README.md`）。
- 最终门禁：fixpoint **51,019,172 bytes identical**；**460 passed / 0 failed**
  （460 checks，868 captures）；`checkrepo` ok；**1013 tracked files**。
- 剩余：PowerShell stage0/编解码、MSVC/UCRT 库目录、预编译 seed stage0、
  `benches/run_bench.vel` 的 `find_vcvars`（非构建路径）——保持开放，不写成已清除。

### Stage 3 — Rust 风格目录结构对齐（task-34，completed/merged `db1ea07`）

- 仓库 `benchmarks/`→`benches/`；`vela new` 脚手架 `src/`、`tests/`、`examples/`、
  `benches/`；夹具、manifest/golden 与路径文档同步；PACKAGES/README/ARCHITECTURE
  由 layout-dev 更新。
- **保留 Vela 自有包管理器**（`vela-pkg`、`vela.pkg`、`vela.lock`、
  `[dependency.<name>]`）；不是克隆其他语言的包格式；workspace fixture 仍用
  `packages/`；根仓库仍无 `vela.pkg`，编译器当时仍由 `link-compiler.vel` 拼接
  （历史；task-36 Phase 1/2 后已改为 `compiler/vela.pkg` 8 包 38 模块 workspace）。
- 合并后完整套件/fixpoint/checkrepo 绿；最终数据同 Stage 2。

### Stage 4 — task-36 编译器架构与 FFI/OS 边界（Phase 1–3b 已合入；整体仍 in_progress）

- 已交付：编译器 13 个扁平文件（44,267 行、0 import/pub、拼接自举）→ 真实模块
  树 → `compiler/vela.pkg` workspace（8 包、**38 模块**、`vela.lock`、无拼接、
  包级 DAG 无环）；`llvm_shim` 作为独立 `llvm-sys` 包；`pkg_owner` 分隔符无关
  修复；构建链路（`vela-pkg` + `--pkg-context`）与测试上下文接线；模块行数棘轮；
  `llvm_backend` 拆为 11 模块（含 `lg.vel`，SCC 拓扑）；`sema` 6、`interp` 4、
  `syntax` 3、`driver` 4、`core` 5、`lexer` 2；`llvm_shim` 拆为 3 模块
  （`llvm_c.vel` 集中 130 个 extern（123 LLVM-C + 7 `vela_*`）+ 130 个包装）。
  检查器类型一致性修复（typed handle 不再被 `int` 冒充、async 调用返回 Future、
  `*mut T → *const T`、extern 诊断保留、新增负向测试 `call_arg_int_for_handle`/
  `handle_value_to_int`）与 vela-pkg 数组缓冲 128→512 修正已并入 `2d84e00`。
  最大模块 2,202 行（`interp_exec.vel`，紧 SCC）。设计、阶段与证据见
  [COMPILER_ARCHITECTURE.zh-CN.md](COMPILER_ARCHITECTURE.zh-CN.md)。
- 未交付（保持开放）：`generics`/`resolver` 拆分与三个强连通簇
  （`interp_exec`/`lower_expr`/`parse_grammar`）重构；共享 VM/表/全局状态重；
  std/tools 包化与根 workspace（`std.sys` 仍是 std 模块，不是 `vela.pkg` 包）；
  `pub`/import 精确化与包内可见性（`VM`/`Ctx`/`LG` 字段全 `pub`、无
  `pub(package)`）；增量/并行编译；编译器侧 `llvm_shim` 的 x64 int 指针桥、显式
  `sh` 状态句柄、typed `llvm-sys` 与完整指针/内存模型（task-25）；task-38
  `std.sync`/`std.thread` 重做；task-39 内存行为/stdlib 审计；task-40 完整语言
  设计基线；PowerShell stage0/gzip、MSVC/UCRT 库目录、预编译 seed 等既有残余。
  std 的 47 个 OS/C extern 已由 task-37（合并 `765ebc9`）收口到 `std.sys`，不在
  未交付清单内；但 FFI 仍不是成熟设计（见上）。
- 完成后必须同步所有数据并重新评估剩余清单；不得把上述未交付项说成已解决。

### Stage 5 — P2 语言/运行时/安全/并发/标准库/跨平台/性能（未开始/暂停）

- 重启 task-25（排在 llvm-sys typed ABI 之后）：安全 `&T`/`&mut T`、生命周期/
  NLL、别名约束、`Drop`/部分移动、non-null 引用；typed raw pointers 补
  provenance/边界检查；数组/`str`/`bytes` 切片视图；把 `std.mem` 裸 `int` 地址
  收进安全边界；解释器与 LLVM 双路径拒绝例通过；raw pointers 不冒充安全引用。
- task-38 `std.sync`/`std.thread` 重做（RAII/Send-Sync/泛型通道/typed thread
  spawn）；task-39 内存行为/base64 O(n²)/stdlib 线性构建审计；task-40 完整语言
  设计基线（宏/注解/元编程/条件编译/`import *`/re-export/`pub(crate)`/模块接口/
  泛型 trait 完整形态/切片等，先出 docs 基线）。
- async 方法/async lambda、Send/Sync、M:N 调度；标准库成熟度；跨平台 OS/LLVM-C
  ABI 层。
- 按 ROADMAP 测量协议报告运行时/并发/编译速度原始数据；100× 目标只在同口径
  测量成立时宣称；C++ 对照源在 `benches/` 下恢复/补充后才对当前树下结论。

### 最终门槛（P0 已完成，P0 之后的边界仍开放）

P0 完全自举收口的门槛已全部满足：C/C++ 跟踪源 0、`runtime/` 删除、C 运行时导出
0、Vela 工具链、单一可复现 seed、fixpoint/460/0/checkrepo 绿、文档同步（P0 时为
460/0；当前 `2d84e00` 为 51,378,068 / 462/0 / 1,056 tracked）。**P0 完成不等于
FFI/OS 边界、PowerShell stage0、MSVC/UCRT 库目录、预编译 seed、跨平台与 P2
目标已完成**；task-36 仍 in_progress；这些按 §4/§5 与 ROADMAP P2 继续跟踪。

## 7. 复核口径（当前命令与数据）

当前（`2d84e00`）的入口仍是薄 PowerShell 包装，内层多为 Vela 工具：

```powershell
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Quiet
powershell -ExecutionPolicy Bypass -File tests\run.ps1
powershell -ExecutionPolicy Bypass -File tools\check-repository.ps1
Get-FileHash compiler\bootstrap\vela-seed.exe.gz -Algorithm SHA256
```

预期（main `2d84e00`：Phase 3b + 检查器一致性修复 + vela-pkg 数组参数修正）：

- 构建：`LLVM IR fixpoint (51378068 bytes identical)`，`RESULT: ok`；
- 测试：`462 passed / 0 failed`（462 checks，870 captures，含 `selfhost_fixpoint`）；
- 仓库：`check-repository: 1056 tracked files, limit 5 MB ...`，`RESULT: ok`；
- seed hash：
  `397823F3CD84DCCE877DAA82BAEA6C0D1F34AA5D64D08DB85CBCDF3BD72AE502`；
- 解压 `build/vela.exe`：7,933,440 字节，SHA-256
  `CF9F1F5C95154726B78658EAEB11BF7018CF95FD8D5F508873B7563A2FEB27ED`；
- seed 由已验证 stage2（`build/vela.exe`）用 canonical `tools/seed.ps1 pack` 重打包，
  inflate 往返哈希一致，同一输入二次 pack 字节一致（详见
  `compiler/bootstrap/README.md`）。

数据会随 task-36 等后续合并变化；变化后必须同步本文件、ROADMAP 与
FEATURE_GAP_MATRIX 的基线 commit、数值、hash 与剩余清单，不能沿用旧数字。

## 8. 文档纪律

- 每次自举/布局/架构切片合并后同步：基线 commit、fixpoint、测试数/captures、
  seed 大小与 SHA-256、解压 exe 大小与 hash、tracked files、剩余非 Vela 清单、
  extern 数量与任务状态。
- 不把进行中写成完成；task-36 当前 **in_progress**，不得写成已完成；`-Dev` 是
  单代开发快路径（163s vs 全量 ~5.5min，产物字节一致），**不是验收门禁**，验收
  仍须完整 build+fixpoint+seed+测试。
- 不把 PowerShell stage0/编解码、MSVC/UCRT 库目录、预编译 seed stage0 或 x64 int
  指针桥说成已清除；不把编译器侧 130 个 extern（123 LLVM-C + 7 `vela_*`，
  +130 个包装；driver `_exit` 1 个）/92 个 `vshim_*`（87 `pub`）与 std 的 47 个
  `sys/windows.vel` extern 说成成熟 FFI 设计。
- 明确区分：**基线实测 / 已完成 / 进行中（task-36）/ 暂停（task-25）/ 下一步 / 目标 / 未测量**。
  引用原始证据（`RUNTIME_SELFHOST.zh-CN.md`、`compiler/bootstrap/README.md`、
  `PERFORMANCE_SAFETY_BASELINE.md`、`PERFORMANCE_ARENA_BASELINE.md` 等）与确切
  commit。
