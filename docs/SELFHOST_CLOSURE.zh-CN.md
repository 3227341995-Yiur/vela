# Vela 完全自举收口：定义、验收与剩余边界

状态基线：main **`6590f11`**（2026-12-30）。**P0 完全自举收口已完成并
合并**（task-32/33/34/35 均已 completed/merged），task-37 已合并（stdlib sys 边界，
`765ebc9`），task-36 Phase 1/2/3a 在 `592cf6a`、Phase 3b + 检查器一致性修复 +
vela-pkg 数组参数修正在 `2d84e00` 已合并；此后 llvm-abi（`eba68d9`：typed
`llvm_sys`、9 包 DAG、模块私有 raw extern）、ptr-model（`c4d0c86`）、task-40
语言设计基线（`7a21b21`）、task-39 第一切片（`2581dd1`）、safety-api 第一切片
（`7ea5821`）、safe-refs 第一切片（`c79dbc7`）、task-19 的 `-Dev`/`VELA_NO_OPT`/
`-Shards N`、safe-refs 第二切片（`de21926`）、仅 Vela 的内容哈希构建/测试缓存
（`f777fa3`）、工具链 size 档（`01d8e3f`，`74d2b61`/`37a996e`/`92714b4`）以及
脚本源码减半（`88165cd` 合并 `team/scripts-core`、`6590f11` 合并
`team/scripts-pkg`）已合入。
一句话结论：仓库没有 C/C++ 跟踪源，`runtime/` 已删除，LLVM-C
桥是 Vela（typed `llvm_sys` + `llvm_shim`），bootstrap/build/test/check 逻辑在 Vela
工具中，PowerShell 只剩最小 stage0 包装与 gzip 编解码，引导 seed 是唯一入库二进制
且可复现。**但这不是“无外部 ABI、无 seed、无脚本”的完全自举**：FFI 设计、
PowerShell seed 编解码、MSVC/UCRT 库目录、预编译 seed stage0、Windows-only/
LLVM-C ABI 仍是明确剩余债；task-36 仍 **in_progress**：Phase 1–3b + llvm-abi
第一切片已合入，剩余大模块/SCC 簇、共享 VM/表/全局状态、import/pub 词法近似、
`VM`/`Ctx`/`LG` 字段全 `pub`、无 `pub(package)`、`llvm_shim` 内部 int 句柄表/
状态块、std/tools 包化、增量/并行编译等见 §4。task-25 仍 **in_progress/未完成**
（safe-refs 第一、第二切片已合入但远未完整）；task-38/39 未完成（task-39 第一
切片已落）；task-40 基线已完成；硬指标均未达成/未认证。**未完成的目标必须如实
保留**：size 档未达减半（compiler 4,976,128 B −40.85%、seed 1,767,303 B
−35.03%；vela-pkg.exe 345,600 B，其余二进制不变）、小工具减半受静态 CRT 地板
限制、task-36 剩余/并发/arena/分配/结构空白未完成、硬指标未认证。**脚本源码
已减半**（`88165cd`/`6590f11` 已合入；四项合计 5,636 行/203,676 B → 2,717 行/
99,734 B，保留 48.2% 行/49.0% 字节；**不是代码量减半**：纯代码行 4,744→2,698
−43.1%，注释 572→19、空行 320→0、2 空格缩进；注释大幅精简是总行数/字节达标
的一部分）。

关联文档：[ROADMAP.zh-CN.md](ROADMAP.zh-CN.md) ·
[FEATURE_GAP_MATRIX.zh-CN.md](FEATURE_GAP_MATRIX.zh-CN.md) ·
[RUNTIME_SELFHOST.zh-CN.md](RUNTIME_SELFHOST.zh-CN.md) ·
[ARCHITECTURE.zh-CN.md](ARCHITECTURE.zh-CN.md) ·
[PACKAGES.zh-CN.md](PACKAGES.zh-CN.md) ·
[FFI_BOUNDARY.zh-CN.md](FFI_BOUNDARY.zh-CN.md)

## 1. 严格定义（P0 采用的口径）

“完全自举收口”指以下条件同时成立：

1. **语言实现自举**：词法、语法、模块、泛型、类型检查、解释器、LLVM IR 生成与
   驱动来自 `compiler/pkgs/*/src/*.vel`（Vela，当前 9 个包、40 个库模块；P0 时为
   8 包 38 模块）；没有用 C/C++ 或其他语言实现的 Vela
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
- “LLVM-C shim C 已删除、桥是 Vela” ≠ “FFI 设计完成”：编译器侧 typed `llvm_sys`
  第一切片已落（12 个 opaque 句柄空 struct、129 个私有 LLVM-C `unsafe extern c
  def`、129 个 typed `pub unsafe def llvm_c_*`、`vela_mem.vel` 的 7 个 `vela_*`
  原始内存 helper；`abi_bridge.vel` 是 `llvm_shim` 内部 int 句柄/状态块 ↔ typed
  句柄的唯一转换层，`sh_llvm_c_*` 129 个一调用转发；driver 另有 1 个私有 `_exit`），但 `llvm_shim` 内部 int 句柄
  表/状态块、`abi_bridge.vel`、7 个 `vela_mem_*` int 地址、`size_t` 等 x64 int、
  无所有权/生命周期句柄类型、无 32 位/非 Windows 仍是 task-36 的 FFI 边界重设计
  对象（I-06/I-07 完整项未完成）。标准库的 47 个 OS/C extern 已由 task-37
  （合并 `765ebc9`）收口到 `library/std/src/sys/windows.vel`，业务模块 0 extern；
  safety-api（`7ea5821`）后 `std.mem` 裸地址入口与 `std.bytes` 裸访问为
  `unsafe def`、`Buffer` move-only、`Channel` 不透明 typed handle、codec/free/
  unlock/wait/join/shutdown 为 `unsafe def`，但 unsafe 内部仍无运行期检查，
  `std.sys` 仍是 std 模块、Windows-only，不等于 FFI 已成熟（见
  `FFI_SYS_BOUNDARY.zh-CN.md`）。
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
| stage0 引导 | 预编译 stage0 编译器 | 预编译 `compiler/bootstrap/vela-seed.exe.gz`（**1,767,303 字节**，可复现，SHA-256 `DE0CFCD8...`） | **不可避免的冷启动二进制**；已最小化到单一 tracked 资产、有 hash、可复现；仍是预编译 stage0 |
| 构建/测试驱动 | Rust 实现的 bootstrap/build 工具 | **已 Vela 化**：`tools/build.vel` **815 行/30,072 B**（原 1,628 行/59,524 B；含内容哈希构建/测试缓存 `f777fa3`）、`tools/check-repository.vel` 254 行/10,488 B（原 524/18,127 B）、`tests/run_tests.vel` 406 行/15,167 B（原 994/36,359 B）；`tools/vela-pkg.vel` 1,242 行/44,007 B（原 2,490/89,666 B）；`tools/link-compiler.vel` 已删除 | 工具逻辑已自举；PowerShell 只剩 stage0/编解码/薄包装（见 §5.1）；`-Dev`/`VELA_NO_OPT`/`-Shards N`/`VELA_SIZE_OPT`/`VELA_NO_CACHE` 已加入；**脚本源码已减半**（`88165cd`/`6590f11`；四项合计 5,636 行/203,676 B → 2,717 行/99,734 B，保留 48.2% 行/49.0% 字节；纯代码行 4,744→2,698 −43.1%，注释 572→19、空行 320→0、2 空格缩进） |
| LLVM 绑定层 | rustc 的 LLVM 绑定/包装 | 两个包：独立叶子 `compiler/pkgs/llvm_sys`（12 个 opaque 句柄空 struct、129 个私有 LLVM-C `unsafe extern c def`（按 LLVM 23.1.1 头文件核对；旧 130/123 有误；size 档新增 `LLVMGetFirstFunction`/`LLVMGetNextFunction`/`LLVMCountBasicBlocks`/`LLVMGetValueName2`，125→129）、129 个 typed `pub unsafe def llvm_c_*`；`vela_mem.vel` 7 个 `vela_*` 原始内存 helper）；`compiler/pkgs/llvm_shim`（3 模块：`llvm_shim.vel` 1,866 行 + `shim_helpers.vel` 1,682 行，92 个 `unsafe def vshim_*`（87 个 `pub`），`abi_bridge.vel` 581 行 = 内部 int 句柄/状态块 ↔ typed 句柄的唯一转换层，`sh_llvm_c_*` 129 个一调用转发）；driver 另有 1 个私有 `_exit` extern | **typed llvm_sys 第一切片已落**；`llvm_shim` 内部 int 句柄表/状态块、`abi_bridge.vel`、7 个 `vela_mem_*` int 地址、`size_t` 等 x64 int、显式 `sh` 状态句柄、无所有权/生命周期句柄类型仍是明确债（COMPILER_ARCHITECTURE 文末附录；I-06/I-07 完整项未完成） |
| 标准库外部调用 | 平台库/系统调用封装 | task-37（合并 `765ebc9`）：47 个 `unsafe extern c def` 全部集中在 `library/std/src/sys/windows.vel`（唯一原始 ABI 文件，声明私有 + `pub unsafe def win_*` bridge）；`sys/mod.vel` 是 typed PAL 门面；业务模块 0 extern。safety-api 后 `std.mem` 裸地址入口/`std.bytes` 裸访问为 `unsafe def`、`Buffer` move-only、`Channel` 不透明 typed handle、codec/free/unlock/wait/join/shutdown 为 `unsafe def`；`Mutex`/`Condvar` 仍 Copy typed handle、`std.thread` 仍单字入口 | **已收口为 std.sys 模块层**；不是独立 `vela.pkg` 包、平台仍只有 Windows、能力仍是词法 `unsafe` 加人工契约；unsafe 内部无运行期检查；RAII/Drop/Send/Sync/泛型通道/typed thread spawn/M:N 仍缺（task-38；见 `docs/FFI_SYS_BOUNDARY.zh-CN.md`） |

结论：完全自举的标准不是“消灭一切外部依赖”，而是——**Vela 语义与构建逻辑由 Vela
实现；外部只留下不可避免的 LLVM/OS ABI；引导只有最小可复现的 stage0 seed；任何
剩余非 Vela 文件与 FFI 债都在清单里并带验收标准。** 因为 LLVM/OS 不可避免，不能
顺势把散落 extern、x64 int 指针桥、PowerShell stage0 或 MSVC 库目录视为“已解决”。

## 3. 已完成清单（P0 时 `6d0c60b` 的证据保留；当前数据见状态基线与 §4，带 * 的为当前值）

| 项目 | 事实 | 证据 |
|---|---|---|
| 编译器由 Vela 实现 | `compiler/vela.pkg` workspace：**当前 9 个包、40 个库模块**（`compiler/pkgs/<pkg>/src/*.vel`，42 个 `.vel` 含 2 个 bin；约 45.5k 行；core、lexer、syntax、sema、interp、llvm_shim、**llvm_sys**、llvm_backend、driver）；P0 时为 8 包 38 模块、45,373 行（非空 43,765）；真实 file=module、`pub`、`from ... import ...`；LLVM 是唯一原生后端；旧生成 C 编译器 `vela.c` 与 old-emitter→C 路径早已删除 | `compiler/pkgs/`、`docs/COMPILER_ARCHITECTURE.zh-CN.md` |
| 运行期语义与 C 运行时清零 | 运行期 helper 由 LLVM 后端生成 `vl$*`；C 运行时导出 **0**（0 个 `vela_llvm_*` + 0 个 raw `vela_*`）；`runtime/vela_runtime.h`、`runtime/vela_llvm_runtime.c` 已删，链接不带 runtime object | `RUNTIME_SELFHOST.zh-CN.md`、`6d0c60b` |
| C/C++ 源与 `runtime/` 清除 | **C/C++ 跟踪文件 0**；`runtime/vela_llvm_shim.c`（3,162 行 / 109,572 字节）与 `runtime/vela_llvm_shim.h`（763 行 / 44,016 字节）合计 3,925 行 / 153,588 字节已删除；`runtime/` 目录消失；`tools/gen-shim-decls.ps1`（246 行 / 12,474 字节）已删除 | `6dee340`、`git ls-files` |
| LLVM-C 桥迁入 Vela | P0/Phase 3b：`compiler/pkgs/llvm_shim` 3 模块（`llvm_shim.vel` 1,793 行、`shim_helpers.vel` 1,654 行、`llvm_c.vel` 661 行；`llvm_c.vel` 130 个 `unsafe extern c def` = 123 LLVM-C + 7 个 `vela_*` 原始内存 helper；+ 130 个 `llvm_c_*` 薄包装；92 个 Vela `unsafe def vshim_*`，87 个 `pub`；driver `_exit` 1 个）；**当前（`6590f11`）**：typed `llvm_sys` 包（12 个 opaque 句柄空 struct + 129 个私有 LLVM-C `unsafe extern c def` + 129 个 typed `pub unsafe def llvm_c_*`；`vela_mem.vel` 7 个 `vela_*` 原始内存 helper）与 `llvm_shim`（`llvm_shim.vel` 1,866 + `shim_helpers.vel` 1,682 + `abi_bridge.vel` 581 行，92 个 `unsafe def vshim_*`，87 个 `pub`；`llvm_c.vel` 已删除；`abi_bridge.vel` 是内部 int 句柄/状态块 ↔ typed 句柄的唯一转换层，`sh_llvm_c_*` 129 个一调用转发）；句柄表/校验/64 MiB 缓冲/IR/对象输出均 Vela；**剩余债**：`llvm_shim` 内部 int 句柄表/状态块、`abi_bridge.vel`、7 个 `vela_mem_*` int 地址、`size_t` 等 x64 int 仍存在（I-06/I-07 完整项未完成）。`llvm_backend` 只通过 `llvm_shim` 使用 LLVM-C，不依赖 `llvm_sys` | `RUNTIME_SELFHOST.zh-CN.md`、`compiler/pkgs/llvm_shim/`、`compiler/pkgs/llvm_sys/` |
| Vela-native 工具 | **当前（`6590f11`）**：`tools/build.vel` **815 行/30,072 B**（原 1,628 行/59,524 B；构建、workspace check、fixpoint、seed 重打包、包构建冒烟、测试驱动；含 `-Dev`、`VELA_NO_OPT`、`-Shards N` 并行 shard 聚合、内容哈希构建/测试缓存、`VELA_SIZE_OPT`）；`tools/check-repository.vel` 254 行/10,488 B（原 524/18,127 B；含模块行数棘轮与 ABI 门禁）；`tests/run_tests.vel` 406 行/15,167 B（原 994/36,359 B；含 `<shard> <count>` 并行分片）；`tools/vela-pkg.vel` 1,242 行/44,007 B（原 2,490/89,666 B）；`tools/link-compiler.vel` 已删除。P0 时为 668/438/932/2,490。**脚本源码已减半**（`88165cd`/`6590f11`）：四项合计 5,636 行/203,676 B → 2,717 行/99,734 B（保留 48.2% 行/49.0% 字节）；**不是代码量减半**（纯代码行 4,744→2,698 −43.1%，注释 572→19、空行 320→0、2 空格缩进）；功能/CLI/输出/退出码不变（fixpoint 54,736,467、570/0、checkrepo 1,281 tracked、pkg 60/60 一致）；小工具减半仍受静态 CRT 地板限制 | `tools/`、`tests/` |
| PowerShell 缩小 | 仅剩：`tools/build.ps1` 58 行（stage0 启动器）、`tools/seed.ps1` 38 行（gzip 编解码）、`tests/run.ps1` 26 行、`tools/check-repository.ps1` 42 行；`tools/fetch-llvm.ps1` 193 行可选。无 PowerShell 构建/测试/检查逻辑；size 档选择由薄包装透传 `VELA_SIZE_OPT`，未把逻辑塞进 PowerShell | `tools/`、`tests/run.ps1` |
| 无 `cl.exe`/`vcvars` 的构建/链接 | 构建与链接路径不调用 C 编译器、不调用 `vcvars64.bat`/`cl.exe`；MSVC/UCRT 库目录仍是链接输入（`libcmt.lib` 等） | `tools/build.vel`、`compiler/bootstrap/README.md` |
| 单一可复现 seed | **当前 `6590f11`**：`compiler/bootstrap/vela-seed.exe.gz` **1,767,303 字节**，SHA-256 `DE0CFCD8C6CCA5795E78EEC64481C617B48C74407267211E2D5F3FD21D217D4D`；解压 `build/vela.exe` **4,976,128 字节**，SHA-256 `D2DDA0D37EBD3BACDAA2E45DDFD20D692F87B934FE41CDEC17DB76A2627E57E5`；唯一 tracked 二进制；确定性 gzip（`tools/seed.ps1`）+ `/brepro`；由已验证 stage2 经 canonical codec 重打包，inflate/repack 往返哈希一致、稳态重生成可复现。P0 时 2,564,457 字节 / `397823F3...`；`c79dbc7` 时 2,693,851 字节/解压 8,334,848 字节；size 前 2,719,827 字节/解压 8,412,672 字节（历史） | `compiler/bootstrap/README.md` |
| 构建与测试数据 | **当前 `6590f11`**：LLVM IR fixpoint **54,736,467 bytes identical**（比较两代默认 O2 IR）；完整测试 **570 passed / 0 failed**（570 checks，1,010 captures，含 `selfhost_fixpoint`；引用用例 11 run + 42 refuse），真实全量两次 570/0；`checkrepo` ok（**1,281 tracked files**）；C/C++ 跟踪源 0；ignored 0。P0 时为 51,019,172 / 460/0；2d84e00 为 51,378,068 / 462/0；llvm-abi 为 52,067,667 / 487/0；safety-api 为 517/0；safe-refs 第一切片为 546/0、974 captures、54,242,435（均为历史） | 本次复核 / `ROADMAP.zh-CN.md` §0 |
| 工具链 size 档 | **当前 `6590f11`**：`VELA_SIZE_OPT=oz\|os\|off`（默认 `oz`）；compiler.exe/vela.exe 8,412,672→**4,976,128 B（−40.85%，59.15%）**；seed gz 2,719,827→**1,767,303 B（−35.03%，64.97%）**；build.exe 217,600→195,584（−10.1%）；vela-pkg.exe 586,752→**345,600 B**（−41.1%；脚本减半使 size 档产物由 418,816 进一步降到 345,600，其余工具二进制不变）；check-repository.exe 180,224→172,544（−4.3%）；run_tests.exe 209,408→191,488（−8.6%）；vela-lexer.exe 270,848 未变。**二进制未达减半**。代价：完整稳态构建约 428s（过渡约 498s；原 O2 约 276s；自编译 size 档 262–311s vs O2 63–86s）；`-Dev` 88s。用户程序默认 O2 不变，`-Dev` 自编译 O2，fixpoint 比较两代默认 O2 IR | `compiler/bootstrap/README.md`、`ROADMAP.zh-CN.md` §0 |
| 内容哈希构建/测试缓存 | **当前 `6590f11`**：仅 Vela 实现（`f777fa3`，`tools/build.vel`，`build/cache`，64 位 FNV 双哈希内容键含 `VELA_NO_OPT`/`VELA_STD`/`VELA_SELF`/生效的 `VELA_SIZE_OPT` 档等；失败不缓存；`-Filter`/`-UpdateDigests` 永远真跑；`VELA_NO_CACHE=1` 绕过）。热实测（`team/scripts-core` 分支，脚本重构后）：`build\build.exe -Quiet` **0.78–1.1s**、热全量测试 **1.0s**；经未改 PowerShell stage0 `tools\build.ps1 -Quiet` 热全量 **3.3s**（**未达 100×/2.5s**，瓶颈=inflate seed 0.46s + 用 seed 重编译 `build.vel` 约 1.5–2s + 缓存命中约 0.8–1.1s + PS 启动/复制 DLL；此前 `92714b4` 的 0.56s/0.76s/1.10s 与 2.79–4.13s 约 80–95× 为历史） | `tools/build.vel`、`ROADMAP.zh-CN.md` §0 |
| 目录布局 | Rust 风格（task-34，合并 `db1ea07`）：仓库 `benchmarks/`→`benches/`；`vela new` 脚手架 `src/`、`tests/`、`examples/`、`benches/`；PACKAGES/README/ARCHITECTURE 路径已同步；**保留 Vela 自有包管理器**（`vela-pkg`、`vela.pkg`、`vela.lock`、`[dependency.<name>]`）；workspace fixture 仍用 `packages/` | `db1ea07`、`6d0c60b`、`PACKAGES.zh-CN.md` |
| 基准 | `benches/` 只有 Vela 源与 `benches/results/` 历史原始结果；C++ 对照源与旧 benchmark `.ps1` 此前已删除 | `git ls-files benches` |
| 文档 | task-35 已合入（`56b08ac`）；P0 时按 `6d0c60b` 同步；当前按 `6590f11` 同步（脚本源码减半：四项 5,636 行/203,676 B → 2,717 行/99,734 B，纯代码行 4,744→2,698；缓存热实测更新为 0.78–1.1s/1.0s/3.3s）ROADMAP 中英、ARCHITECTURE、COMPILER_ARCHITECTURE（中英）、FFI_*、FEATURE_GAP_MATRIX、STD_AUDIT、CONCURRENCY_MODEL、ASYNC_MODEL、PACKAGES、TYPE_SYSTEM_AUDIT、ITERATORS、RUNTIME_SELFHOST、README、CONTRIBUTING 与本文件（历史数字保留） | 本次 docs-sync 提交 |

## 4. 未完成 / 剩余债与下一步

### 4.1 task-36（arch-dev；Phase 1–3b 与 llvm-abi 第一切片已合入，整体仍 in_progress；剩余见 COMPILER_ARCHITECTURE）

- **已合入（Phase 1–3b）**：`compiler/src` 的 13 个扁平文件（44,267 行、
  0 import、0 pub）变为真实模块树并收敛为 `compiler/vela.pkg` workspace（P0 时
  8 个包：`core`、`lexer`、`syntax`、`sema`、`interp`、`llvm_shim`、`llvm_backend`、
  `driver`；38 个模块、45,373 行（非空 43,765），`compiler/vela.lock` 提交）。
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
- **已合入（llvm-abi，`eba68d9`，I-06/I-07 第一切片；当前 129）**：新增独立叶子包
  `compiler/pkgs/llvm_sys`——12 个 opaque 句柄空 struct、129 个私有 LLVM-C
  `unsafe extern c def`（按 LLVM 23.1.1 头文件逐项核对；旧 130/123 有误；当时
  125，size 档为 `iroutliner` 新增 `LLVMGetFirstFunction`/`LLVMGetNextFunction`/
  `LLVMCountBasicBlocks`/`LLVMGetValueName2` 后为 129）、
  129 个 typed `pub unsafe def llvm_c_*` 包装；7 个 `vela_*` 原始内存 helper 在
  `llvm_sys/src/vela_mem.vel`（`vela_mem_*`，仍 int 地址）。`llvm_shim/src/
  llvm_c.vel` 删除；`abi_bridge.vel` 是 shim 内部 int 句柄/状态块 ↔ typed 句柄的
  唯一转换层（`ptr_from_int`/`ptr_to_int` 仅此文件）；`llvm_shim.vel` +
  `shim_helpers.vel` 仍 92 个 `unsafe def vshim_*`（87 个 `pub`）；`llvm_backend`
  不直接依赖 `llvm_sys`；driver 单个私有 `_exit` raw extern；`llvm_shim`/
  `llvm_backend`/其它包 0 个 raw extern。语言级补齐多文件 extern 私有作用域
  （`name$<file>`，后端擦除后缀恢复 C 符号）、C 原型命名与符号恢复。编译器成为
  **9 包、40 个库模块**（42 个 `.vel` 含 2 个 bin）的 workspace。std 的 47 个
  OS/C extern 已由 task-37（合并 `765ebc9`）收口到 `library/std/src/sys/windows.vel`
  与 `std.sys` 门面，业务模块 0 extern；safety-api（`7ea5821`）后 `std.mem` 裸地址
  入口/`std.bytes` 裸访问为 `unsafe def`、`Buffer` move-only、`Channel` 不透明
  typed handle、codec/free/unlock/wait/join/shutdown 为 `unsafe def`（`std.sys`
  仍是 std 模块而非独立包，平台仍只有 Windows）。**仍开放**：`generics.vel`
  2,167 与 `resolver.vel` 2,058 的拆分；`interp_exec.vel` 2,300、`lower_expr.vel`
  2,296、`parse_grammar.vel` 2,109 三个强连通簇需先重构相互递归形状才能降到
  2,000 以下（checkrepo 过渡额度：`lower_expr`/`interp_exec` 2,300、
  `parse_grammar`/`generics` 2,200、`resolver` 2,100）；共享 VM/表/全局状态重；
  模块间 `pub` 面变宽（`shim_helpers.vel` 119、`ir_builder.vel` 101、
  `interp_tables.vel` 77 个 `pub def` 等），`VM`/`Ctx`/`LG` 字段全 `pub`，没有
  `pub(package)`；import/pub 仍是词法级近似；`llvm_shim` 内部 int 句柄表/状态块、
  `abi_bridge.vel`、7 个 `vela_mem_*` int 地址、`size_t` 等 x64 int、无所有权/
  生命周期句柄类型、无 32 位/非 Windows 仍是 FFI 债（I-06/I-07 完整项未完成）；
  std/tools 包化与根 workspace（Phase 4）；`pub`/import 精确化；模块级增量/并行
  编译无（构建/测试内容哈希缓存 `f777fa3` 已合入，但不是模块级增量编译）；
  PowerShell stage0/编解码、MSVC/UCRT 库目录、预编译 seed stage0 仍是既有外部
  债务。

### 4.2 其他未完成项

- **task-25（in_progress，第一、第二切片已合入 `c79dbc7`/`de21926`，远未完整）**：
  安全引用第一切片：`&T`/`&mut T`、`&place`/`&mut place`、`*r` 读、`*r = v`/
  `(*r).f = v`/`(*r)[i] = v` 写；函数参数可引用；保守词法借用检查（共享可并存、
  可变独占、借用期间防写/移动/再借用；共享/可变冲突、非 mut 取 `&mut`、通过
  `&T` 写、从引用移出、返回引用、引用字段/数组/临时借用/闭包捕获/调用实参别名
  冲突等拒绝）；`&T` Copy、`&mut T` move-only；解释器 `interp_ref.vel` + LLVM
  双路径一致；5 run + 24 refuse（`ref_*`）。**安全引用第二切片（`de21926`，
  `fedf774`，task-25 phase 2）**：返回引用（函数恰好一个引用参数时的单输入生命
  周期省略）、`&*r`/`&mut *r` 重借用、`*r += v` 复合赋值、通过引用调方法（自动
  解引用）；`sema/check_ref.vel` 等落地；引用测试变为 **11 run + 42 refuse**；
  全量 **570 checks（1,010 captures）**，解释器/LLVM 双路径一致。typed raw
  pointers 已全 pointee（ptr-model，bool/f32/struct/array/嵌套/函数/泛型等，
  `addr_of` place、alloc/realloc/memcpy/alignment/cast、泛型交互）。**仍缺**：
  NLL/最后使用分析、显式生命周期参数（`'a`）、多输入引用消歧、引用字段/struct/
  enum/数组/闭包/全局聚合、方法返回引用、引用与 raw pointer/FFI 转换、
  Send/Sync/async 引用、`Drop`/部分移动、真正 non-null 引用、provenance/边界/UB
  检测、数组/`str`/`bytes` 切片视图（只有 `str` 的 `s[a:b]`/`s[a:]`）；借用是
  根绑定粒度（`&mut s.a` 与 `&s.b` 冲突）。安全引用仍保守，**不可宣称比 Rust
  安全**。`std.mem` 裸地址 API 已改为 `unsafe def`，但仍是 unsafe 边界而非安全
  抽象。task-25 完成前不得声称内存安全或生产成熟。
- **task-38（开放，未完成）**：`std.sync`/`std.thread` 重做——RAII/Drop/guard、
  `Mutex<T>`+poisoning、静态 Send/Sync、泛型 `Sender[T]`/`Receiver[T]`、typed
  thread spawn、M:N。safety-api 已把 raw 地址/伪造句柄/误用 free 等入口改为
  `unsafe def` 或私有字段拒绝；但 `Mutex`/`Condvar`/`Channel`/`Thread` 仍是 Copy
  值、无所有权/生命周期，codec 仍公开为 `unsafe def`，`std.thread` 仅
  `(int) -> None` 单字入口、typed handle 不能安全跨线程，unsafe 内部无运行期
  边界/悬垂/double-free/数据竞争检查。
- **task-39（第一切片已合入 `2581dd1`，其余开放）**：encoding/str/path 线性化
  （base64/hex/percent/utf16/utf32、replace/upper/lower/repeat/pad_left、
  path.normalize）；8 KiB encoding 峰值 **651.2 MB/385ms → 2.68 MB/17ms**；新
  100 KiB **42ms/8.5MB**；旧 base64 100 KiB 理论 8.89GB。仍开放 runtime
  `ll_concat_into` malloc 不释放/arena 回收、std 其他 O(n log n) 复制、分配统计/
  上限/OOM、compiler 内部拼接热点。
- **task-40（已完成，`7a21b21`）**：完整语言设计基线——
  `docs/LANGUAGE_DESIGN_BASELINE.zh-CN.md`：11 域 241 条机制、P0 42/P1 140/P2 59、
  19 个提案。宏/注解/cfg/const eval/`import *`/re-export/分组导入/`pub(crate)`/
  模块接口/prelude/完整 trait/切片等仍是结构性空白（有基线不等于已实现）。
- **task-19（进行中，未达 100×）**：`-Dev` 单代开发快路径（seed 解压 → 构建包
  工具 → check 编译器 workspace → 一次自编译 → 晋升 `build/vela.exe`，跳过
  stage2 IR/fixpoint/seed 重打包/包构建冒烟；size 档实测 163s → 88s，O2 时 82s、
  97s 与热机 56s 为历史；**不是验收门禁**）；`VELA_NO_OPT=1` 配 `-Dev`/
  `-TestOnly` 跳过 O2（仅 dev；输出未优化，不能用于验收；未优化编译器解析大型源
  会栈溢出，测试验收必须用正常 O2 编译器）；`VELA_SIZE_OPT=oz|os|off` 工具链
  size 档（默认 `oz`；用户程序默认 O2 不变；**未达减半**：compiler 8,412,672→
  4,976,128 B −40.85%、seed 2,719,827→1,767,303 B −35.03%；build.exe 217,600→
  195,584（−10.1%）；vela-pkg.exe 586,752→**345,600 B**（−41.1%；脚本减半使 size
  档产物由 418,816 进一步降到 345,600，其余工具二进制不变）；check-repository.exe
  180,224→172,544（−4.3%）；run_tests.exe 209,408→191,488（−8.6%）；vela-lexer.exe
  270,848 未变；完整稳态构建约 428s，过渡约 498s，原 O2 约 276s，自编译 size 档
  262–311s vs O2 63–86s）；`-Shards N` 并行测试（`tests/run_tests.vel` 参数
  `<shard> <count>`，path hash 分片、fixpoint 独占最后 shard、每 shard 独立
  capture/summary/`.done`；`tools/build.vel` 生成 batch、后台启动、等待、聚合
  日志；`-UpdateDigests`/`-Filter` 仍串行）；**6 shards 全量 570/0 冷实测约
  136–181s**（旧 546 时 136–163s、串行约 496s/500s 为历史）；**仅 Vela 的内容
  哈希构建/测试缓存已合入**（`f777fa3`，`tools/build.vel`，`build/cache`，64 位
  FNV 双哈希内容键含 `VELA_NO_OPT`/`VELA_STD`/`VELA_SELF`/生效的 `VELA_SIZE_OPT`
  档；失败不缓存；`-Filter`/`-UpdateDigests` 永远真跑；`VELA_NO_CACHE=1` 绕过）：
  热实测（`team/scripts-core` 分支，脚本重构后）`build\build.exe -Quiet`
  **0.78–1.1s**、热全量测试 **1.0s**；经未改 PowerShell stage0
  `tools\build.ps1 -Quiet` 热全量 **3.3s**（**未达 100×/2.5s**，瓶颈=inflate
  seed 0.46s + 用 seed 重编译 `build.vel` 约 1.5–2s + 缓存命中约 0.8–1.1s + PS
  启动/复制 DLL；此前 `92714b4` 的 0.548–0.611s/0.76s/1.10s 与 2.79–4.13s 约
  80–95× 为历史）。**脚本源码已减半**（`88165cd`/`6590f11` 已合入：`tools/build.vel`
  815 行/30,072 B、`tests/run_tests.vel` 406/15,167 B、`tools/check-repository.vel`
  254/10,488 B、`tools/vela-pkg.vel` 1,242/44,007 B；四项合计 5,636 行/203,676 B
  → 2,717 行/99,734 B，保留 48.2% 行/49.0% 字节；**不是代码量减半**：纯代码行
  4,744→2,698 −43.1%，注释 572→19、空行 320→0、2 空格缩进；fixpoint
  54,736,467、570/0、checkrepo 1,281 tracked、pkg 60/60 一致）；小工具减半受
  静态 CRT 地板限制；增量模块/前端缓存、并行 lowering/构建未做；对比 rustc 100×
  无同口径基线、未测未达。
- **task-15（pending，backlog）**：内建函数表清理、错误/诊断统一、语法补全
  （default/keyword/varargs/splat、推导式、装饰器/上下文管理器、typed
  parallel-for 等）。
- **P2 其余项（未开始）**：async 方法/async lambda、Send/Sync、M:N 调度、标准库
  成熟度、跨平台、性能与编译速度的完整测量；详见 ROADMAP P2。

## 5. 剩余非 Vela 文件与依赖逐项说明

### 5.1 仓库内非 Vela 文件

`6d0c60b`：**C/C++ 文件 0**；**PowerShell 5 个**（4 个必需 + 1 个可选）；**预编译
seed 1 个**。PowerShell 合计约 346 行（P0 时 52+38+26+37+193，历史）；当前
`6590f11` 为 58+38+26+42+193 = 357 行（4 个必需脚本 164 行 + 可选下载器 193 行）。

| 文件 | 现状与职责 | 为什么还在 | 验收 / 替代 | 任务 |
|---|---|---|---|---|
| `tools/build.ps1` | 58 行（P0 时 52）；stage0 启动器：复制 `LLVM-C.dll` 到 `build/`、用 `seed.ps1` 解压 seed 为 `build/vela.exe`、用 seed 编译 `tools/build.vel` 为 `build/build.exe`、转发参数（含 size 档的 `VELA_SIZE_OPT` 透传） | 干净检出在 Vela 工具可运行前需要解压/启动 stage0 | 保持最小 stage0；不得重新承载构建逻辑；若未来不需要，删除并同步文档 | task-33 已完成；残余 |
| `tools/seed.ps1` | 38 行；gzip 编解码（`inflate`/`pack`），使用 .NET `GZipStream`；`pack` 写无时间戳的确定性 gzip 头 | Vela 尚无 gzip 原语；它是规范 seed 编解码的一部分，保证 seed 可复现 | 固定规范与输出 hash；若 Vela 增加等价 gzip 或 seed 形态改变，替换/删除 | task-33 已完成；残余 |
| `tests/run.ps1` | 26 行；若缺 `build/build.exe` 先执行 `tools/build.ps1 -Quiet`，然后转发给 `build.exe -TestOnly` | 干净的测试入口包装；不含测试逻辑 | 只做转发；测试逻辑保持在 `tests/run_tests.vel` | task-33 已完成；残余 |
| `tools/check-repository.ps1` | 42 行（P0 时 37）；构建并运行 `tools/check-repository.vel`，转发 `-MaxMB` 与 size 档 | 在 `build/vela.exe` 缺失时可先触发构建；卫生检查逻辑在 Vela | 保持薄包装；逻辑只在 `check-repository.vel` | task-33 已完成；残余 |
| `tools/fetch-llvm.ps1` | 193 行；下载/解压固定版本 LLVM 23.1.1（`LLVM-C.dll`、`lld-link`、头文件、`LLVM-C.lib`） | 可选开发环境准备脚本；LLVM 仍是不可避免的外部后端 | 可选助手；固定版本并校验；不得成为无记录的隐含下载路径 | task-33 已完成；残余/可选 |
| `compiler/bootstrap/vela-seed.exe.gz` | **1,767,303 字节**（SHA-256 `DE0CFCD8C6CCA5795E78EEC64481C617B48C74407267211E2D5F3FD21D217D4D`，解压 4,976,128 字节、SHA-256 `D2DDA0D37EBD3BACDAA2E45DDFD20D692F87B934FE41CDEC17DB76A2627E57E5`）；gzip 压缩的原生引导编译器；唯一 tracked 二进制 | 冷启动 stage0；由 LLVM 后端从 Vela 源码生成；运行时加载外部 `LLVM-C.dll` | **保留为唯一 stage0**；大小/hash/可复现流程记录在 `compiler/bootstrap/README.md`；由已验证 stage2 经 canonical codec 重打包，inflate/repack 往返哈希一致、稳态重生成可复现；不得再出现第二个引导二进制 | task-33 已完成；残余（P0 时为 2,564,457 字节；`c79dbc7` 为 2,693,851 字节；size 前 2,719,827 字节，历史） |

说明：

- C/C++ 源已清零：`runtime/` 目录不存在；`vela_llvm_shim.c/.h` 已删除；
  `tools/gen-shim-decls.ps1` 已删除；`git ls-files` 无 `.c`/`.h`/`.cpp`。
- Vela 工具（不属于非 Vela 文件，当前 `6590f11`）：`tools/build.vel` **815
  行/30,072 B**（原 1,628 行/59,524 B；含内容哈希构建/测试缓存）、
  `tools/check-repository.vel` 254 行/10,488 B（原 524/18,127 B）、
  `tests/run_tests.vel` 406 行/15,167 B（原 994/36,359 B）、`tools/vela-pkg.vel`
  1,242 行/44,007 B（原 2,490/89,666 B）；`tools/link-compiler.vel` 已删除。
  **脚本源码已减半**（`88165cd`/`6590f11`）：四项合计 5,636 行/203,676 B →
  2,717 行/99,734 B（保留 48.2% 行/49.0% 字节；纯代码行 4,744→2,698 −43.1%，
  注释 572→19、空行 320→0、2 空格缩进）；固定 size 档下 `vela-pkg.exe` 由
  418,816 降到 345,600 B，其余工具二进制不变；小工具减半受静态 CRT 地板限制。
  `llvm_sys` 包：`llvm_sys.vel` **723 行**（129 个 LLVM-C `unsafe extern c def` +
  129 个 typed 包装 + 12 个 opaque 句柄）、`vela_mem.vel` 51 行（7 个 `vela_*`
  helper）。`llvm_shim` 包 3 个模块：`llvm_shim.vel` **1,866 行**、
  `shim_helpers.vel` **1,682 行**、`abi_bridge.vel` **581 行**（`sh_llvm_c_*`
  129 个一调用转发；`llvm_c.vel` 已删除）。
  编译器最大模块：`interp_exec.vel` 2,300、`lower_expr.vel` 2,296、
  `generics.vel` 2,167、`parse_grammar.vel` 2,109、`resolver.vel` 2,058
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

- **编译器侧（当前 `6590f11`，typed `llvm_sys` 第一切片已落）**：
  `compiler/pkgs/llvm_sys/src/llvm_sys.vel`：12 个 opaque 句柄空 struct、129 个
  私有 LLVM-C `unsafe extern c def`（按 LLVM 23.1.1 头文件逐项核对；旧 130/123
  有误；llvm-abi 时为 125，size 档为 `iroutliner` 新增 `LLVMGetFirstFunction`/
  `LLVMGetNextFunction`/`LLVMCountBasicBlocks`/`LLVMGetValueName2` 后为 129）+
  129 个 typed `pub unsafe def llvm_c_*` 包装，句柄/指针/C 字符串/out 参数
  全部 typed（`*mut T`/`*const T`/`*const u8`/`*mut u8`/`*mut *mut T`）；
  `vela_mem.vel` 7 个 `vela_*` 原始内存 helper（`vela_mem_*`，仍 int 地址）。
  `llvm_shim`（依赖 `llvm_sys`）：`llvm_shim.vel` + `shim_helpers.vel` 92 个
  `unsafe def vshim_*`（87 个 `pub`）；`abi_bridge.vel` 是内部 int 句柄/状态块 ↔
  typed 句柄的唯一转换层（`ptr_from_int`/`ptr_to_int` 仅此文件；`sh_llvm_c_*`
  129 个一调用转发）；driver 另有 1 个
  私有 `_exit` extern；`llvm_shim`/`llvm_backend`/其它包 0 个 raw extern；
  `llvm_backend` 不依赖 `llvm_sys`。多文件程序中非 `pub` raw extern 按模块私有
  （`name$<file>`，后端发符号时擦除后缀），不能被其它模块 import 或裸名调用。
  **仍是明确债（I-06/I-07 完整项未完成）**：`llvm_shim` 内部 handle 表/状态块仍是
  int、`abi_bridge.vel` 转换层、7 个 `vela_mem_*` int 地址、`size_t`/`uint64_t`
  等按 x64 int、无所有权/生命周期句柄类型、无 32 位/非 Windows；`std.sys` 的 47 个
  extern 仍是 x64 int 指针。不是成熟 FFI 设计。
  （历史：Phase 3b 时 `llvm_c.vel` 集中 130 个 `unsafe extern c def` = 123 LLVM-C +
  7 个 `vela_*`，x64 int 指针桥；该文件已删除。）
- `library/std/src`（task-37，合并 `765ebc9`；safety-api，`7ea5821`）：**47 个
  `unsafe extern c def` 全部集中在 `sys/windows.vel`**（唯一原始 ABI 文件，声明
  私有 + `pub unsafe def win_*` bridge）；`sys/mod.vel` 是 typed PAL 门面；业务
  模块 0 extern。safety-api 后 `std.mem` 的 `block/release/load_i64/store_i64/
  load_byte/store_byte/copy/fill` 与对应 8 个 `std.sys.mem_*` 为 `unsafe def`；
  `std.bytes` 的 `text_at/store_text/load_u8/store_u8/append_bytes` 为
  `unsafe def`、`Buffer` move-only；`std.sync.Channel` 是不透明 typed handle
  （私有 int raw、无安全构造/codec、invalid 安全返回错误），`channel_to_word/
  from_word`、mutex/condvar codec、`channel_free/mutex_free/condvar_free`、
  `mutex_unlock`、`condvar_wait`、`thread.join`、`net.shutdown` 为 `unsafe def`；
  `mutex_lock`/wake/`spawn`/`close_socket` 仍安全。unsafe 内部仍无运行期边界/
  悬垂/double-free/数据竞争检查；`Mutex`/`Condvar`/`Channel`/`Thread` 仍无
  RAII/Drop/guard、`Mutex<T>`+poisoning、Send/Sync、泛型通道、typed thread spawn、
  M:N（task-38 未完成）。平台仍只有 Windows；`sys` 是 std 模块而非独立
  `vela.pkg` 包；能力边界仍是词法 `unsafe` 加人工契约；逐符号审计见
  `docs/FFI_SYS_BOUNDARY.zh-CN.md`。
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

### Stage 4 — task-36 编译器架构与 FFI/OS 边界（Phase 1–3b + llvm-abi 第一切片已合入；整体仍 in_progress）

- 已交付（Phase 1–3b）：编译器 13 个扁平文件（44,267 行、0 import/pub、拼接自举）
  → 真实模块树 → `compiler/vela.pkg` workspace（P0 时 8 包、38 模块、`vela.lock`、
  无拼接、包级 DAG 无环）；`pkg_owner` 分隔符无关修复；构建链路（`vela-pkg` +
  `--pkg-context`）与测试上下文接线；模块行数棘轮；`llvm_backend` 拆为 11 模块
  （含 `lg.vel`，SCC 拓扑）；`sema` 6、`interp` 4、`syntax` 3、`driver` 4、
  `core` 5、`lexer` 2；`llvm_shim` 拆为 3 模块。检查器类型一致性修复（typed
  handle 不再被 `int` 冒充、async 调用返回 Future、`*mut T → *const T`、extern
  诊断保留、新增负向测试 `call_arg_int_for_handle`/`handle_value_to_int`）与
  vela-pkg 数组缓冲 128→512 修正已并入 `2d84e00`。
- 已交付（llvm-abi，`eba68d9`）：typed `llvm_sys` 独立叶子包（12 个 opaque 句柄
  空 struct、129 个私有 LLVM-C `unsafe extern c def`、129 个 typed `pub unsafe
  def llvm_c_*`、`vela_mem.vel` 7 个 `vela_*` helper；当时 125，size 档新增 4 个
  后为 129）；`llvm_shim/src/llvm_c.vel`
  删除，`abi_bridge.vel` 为内部 int 句柄/状态块 ↔ typed 句柄唯一转换层；
  `llvm_backend` 不依赖 `llvm_sys`；driver 单个私有 `_exit`；模块私有 raw extern
  （`name$<file>`，后端恢复 C 符号）与 C 原型命名；编译器成为 **9 包、40 个库
  模块**。最大模块 2,300 行（`interp_exec.vel`，紧 SCC）。设计、阶段与证据见
  [COMPILER_ARCHITECTURE.zh-CN.md](COMPILER_ARCHITECTURE.zh-CN.md)。
- 未交付（保持开放）：`generics`/`resolver` 拆分与三个强连通簇
  （`interp_exec`/`lower_expr`/`parse_grammar`）重构；共享 VM/表/全局状态重；
  std/tools 包化与根 workspace（`std.sys` 仍是 std 模块，不是 `vela.pkg` 包）；
  `pub`/import 精确化与包内可见性（`VM`/`Ctx`/`LG` 字段全 `pub`、无
  `pub(package)`）；模块级增量/并行编译（构建/测试缓存 `f777fa3` 已合入，但不是
  模块级增量编译）；编译器侧 `llvm_shim` 内部 int 句柄表/状态块、
  `abi_bridge.vel`、7 个 `vela_mem_*` int 地址、`size_t` 等 x64 int、显式 `sh`
  状态句柄、无所有权/生命周期句柄类型、无 32 位/非 Windows（I-06/I-07 完整项
  未完成）；完整安全引用/内存模型（task-25 in_progress，第一、第二切片已合入但
  远未完整）；task-38 `std.sync`/`std.thread` 重做；task-39 剩余；PowerShell
  stage0/gzip、MSVC/UCRT 库目录、预编译 seed 等既有残余；**size 档未达减半**，
  脚本源码已减半（`88165cd`/`6590f11`；四项 5,636 行/203,676 B → 2,717 行/
  99,734 B，保留 48.2% 行/49.0% 字节；纯代码行 4,744→2,698 −43.1%）。
  std 的 47 个 OS/C extern 已由 task-37（合并 `765ebc9`）收口到 `std.sys`，不在
  未交付清单内；safety-api（`7ea5821`）已收紧 safe 入口；但 FFI 仍不是成熟设计
  （见上）。
- 完成后必须同步所有数据并重新评估剩余清单；不得把上述未交付项说成已解决。

### Stage 5 — P2 语言/运行时/安全/并发/标准库/跨平台/性能（部分开始；多项未完成）

- task-25（in_progress，第一、第二切片 `c79dbc7`/`de21926` 已合入）：已有 `&T`/
  `&mut T`、`&place`/`&mut place`、`*r` 读/写、函数参数引用、保守词法借用检查、
  `&T` Copy/`&mut T` move-only、解释器 `interp_ref.vel` + LLVM 双路径、返回引用+
  单输入生命周期省略、`&*r`/`&mut *r` 重借用、`*r += v`、通过引用调方法，11 run +
  42 refuse；typed raw
  pointers 已全 pointee、addr_of place、alloc/realloc/memcpy/alignment/cast、泛型
  交互。仍缺 NLL/显式生命周期参数（`'a`）、多输入引用消歧、引用字段/struct/enum/
  数组/闭包/全局聚合、方法返回引用、引用与 raw pointer/FFI
  转换、Send/Sync/async 引用、`Drop`/部分移动、non-null 引用、provenance/边界/
  UB 检测、数组/`str`/`bytes` 切片视图；`std.mem` 裸地址 API 已改 `unsafe def`
  （safety-api），但仍是 unsafe 边界而非安全抽象；raw pointers 不冒充安全引用；
  安全引用仍保守，**不可宣称比 Rust 安全**。
- task-38（未完成）：`std.sync`/`std.thread` 重做（RAII/Drop/guard、`Mutex<T>`+
  poisoning、静态 Send/Sync、泛型通道、typed thread spawn、M:N）；safety-api 已
  把 raw 地址/伪造句柄/误用 free 入口改为 `unsafe def` 或私有字段拒绝。
  task-39（第一切片已合入 `2581dd1`，其余开放）：encoding/str/path 线性化；
  仍开放 runtime `ll_concat_into` malloc 不释放/arena 回收、std 其他 O(n log n)
  复制、分配统计/上限/OOM、compiler 内部拼接热点。task-40 完整语言设计基线
  已完成（`7a21b21`：11 域 241 条机制、P0 42/P1 140/P2 59、19 个提案）；宏/
  注解/cfg/const eval/`import *`/re-export/分组导入/`pub(crate)`/模块接口/
  prelude/完整 trait/切片等仍未实现。
- task-19（进行中）：`-Dev`/`VELA_NO_OPT`/`-Shards N`/`VELA_SIZE_OPT`/
  `VELA_NO_CACHE` 已加入；`-Dev` size 档实测 163s → 88s（O2 时 82s、97s 与热机
  56s 为历史；不是验收门禁）；`VELA_NO_OPT=1` 配 `-Dev`/`-TestOnly` 跳过 O2 仅
  dev（未优化编译器解析大型源会栈溢出，不能用于验收）；`-Shards N` 6 shards
  全量 570/0 冷约 136–181s（旧 546 时 136–163s、串行约 496s/500s 为历史）；
  **仅 Vela 的内容哈希构建/测试缓存已合入**（`f777fa3`）：热实测
  （`team/scripts-core` 分支，脚本重构后）`build\build.exe -Quiet`
  **0.78–1.1s**、热全量测试 **1.0s**，经未改 PowerShell stage0
  `tools\build.ps1 -Quiet` 热全量 **3.3s**（未达 100×/2.5s；此前 `92714b4` 的
  0.56s/0.76s/1.10s 与 2.79–4.13s 约 80–95× 为历史）；**size 档已合入但未达
  减半**（compiler 4,976,128 B −40.85%、seed 1,767,303 B −35.03%、
  vela-pkg.exe 345,600 B，完整稳态构建约 428s，原 O2 约 276s）；**脚本源码已
  减半**（`88165cd`/`6590f11`：四项 5,636 行/203,676 B → 2,717 行/99,734 B，
  保留 48.2% 行/49.0% 字节；纯代码行 4,744→2,698 −43.1%，注释 572→19、空行
  320→0、2 空格缩进；小工具减半受静态 CRT 地板限制）；增量模块/前端缓存、并行
  lowering/构建未做；100× rustc 未测未达。
- async 方法/async lambda、Send/Sync、M:N 调度；标准库成熟度；跨平台 OS/LLVM-C
  ABI 层。
- 按 ROADMAP 测量协议报告运行时/并发/编译速度原始数据；100× 目标只在同口径
  测量成立时宣称；C++ 对照源在 `benches/` 下恢复/补充后才对当前树下结论。
- **硬指标均未达成/未认证**：易用对齐 Python、安全比 Rust 更强、运行时比 C++
  更快、构建比 rustc 快 100×、高并发低延迟低内存。

### 最终门槛（P0 已完成，P0 之后的边界仍开放）

P0 完全自举收口的门槛已全部满足：C/C++ 跟踪源 0、`runtime/` 删除、C 运行时导出
0、Vela 工具链、单一可复现 seed、fixpoint/460/0/checkrepo 绿、文档同步（P0 时为
460/0；当前 `6590f11` 为 **54,736,467 / 570/0（1,010 captures）/ 1,281 tracked**）。
**P0 完成不等于 FFI/OS 边界、PowerShell stage0、MSVC/UCRT 库目录、预编译 seed、
跨平台与 P2 目标已完成**；task-36 仍 in_progress；task-25 仍 in_progress；这些按
§4/§5 与 ROADMAP P2 继续跟踪。

## 7. 复核口径（当前命令与数据）

当前（`6590f11`）的入口仍是薄 PowerShell 包装，内层多为 Vela 工具（可选
`VELA_SIZE_OPT=off` 以 O2 构建工具链，或 `VELA_NO_CACHE=1` 绕过构建/测试缓存）：

```powershell
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Quiet
powershell -ExecutionPolicy Bypass -File tests\run.ps1
powershell -ExecutionPolicy Bypass -File tools\check-repository.ps1
Get-FileHash compiler\bootstrap\vela-seed.exe.gz -Algorithm SHA256
```

预期（main `6590f11`，2026-12-30；历史数字见状态基线）：

- 构建：`LLVM IR fixpoint (54736467 bytes identical)`（size 档，比较两代默认 O2
  IR），`RESULT: ok`；稳态完整构建约 428s（过渡约 498s；原 O2 约 276s）；
- 测试：`570 passed / 0 failed`（570 checks，1,010 captures，含 `selfhost_fixpoint`；
  引用用例 11 run + 42 refuse）；真实全量两次 570/0；
  热实测（`team/scripts-core` 分支）：`build\build.exe -Quiet` **0.78–1.1s**；
  冷全量并行（6 shards）约 136–181s（此前 `92714b4` 的 0.71–0.80s/1.10s 热缓存
  数字为历史）；
- 仓库：`check-repository: 1281 tracked files, limit 5 MB ...`，`RESULT: ok`；
- seed hash：
  `DE0CFCD8C6CCA5795E78EEC64481C617B48C74407267211E2D5F3FD21D217D4D`；
- 解压 `build/vela.exe`：4,976,128 字节，SHA-256
  `D2DDA0D37EBD3BACDAA2E45DDFD20D692F87B934FE41CDEC17DB76A2627E57E5`；
- seed 由已验证 stage2（`build/vela.exe`）用 canonical `tools/seed.ps1 pack` 重打包，
  inflate/repack 往返哈希一致、稳态重生成可复现（详见 `compiler/bootstrap/README.md`）。
- `-Dev`/`VELA_NO_OPT`/`-Shards`/`VELA_SIZE_OPT`/`VELA_NO_CACHE` 是开发/并行/缓存
  开关：`-Dev` 不是验收门禁；`VELA_NO_OPT=1` 仅 dev、未优化产物不能用于验收；
  `VELA_SIZE_OPT` 默认 `oz`，用户程序仍默认 O2；验收必须用正常 O2 编译器的
  完整 build+fixpoint+seed 重打包+全量测试。

数据会随 task-36 等后续合并变化；变化后必须同步本文件、ROADMAP 与
FEATURE_GAP_MATRIX 的基线 commit、数值、hash 与剩余清单，不能沿用旧数字。

## 8. 文档纪律

- 每次自举/布局/架构切片合并后同步：基线 commit、fixpoint、测试数/captures、
  seed 大小与 SHA-256、解压 exe 大小与 hash、tracked files、剩余非 Vela 清单、
  extern 数量与任务状态。
- 不把进行中写成完成；task-36 当前 **in_progress**，task-25 仍 **in_progress/
  未完成**（第一、第二切片已合入仍不完整）；`-Dev` 是单代开发快路径（size 档
  实测 163s → 88s；O2 时 82s、97s 与热机 56s 为历史；非验收门禁）；
  `VELA_NO_OPT=1` 仅 dev（未优化产物不能验收）；`VELA_SIZE_OPT` 默认 `oz`
  （用户程序默认 O2）；`VELA_NO_CACHE=1` 绕过内容哈希构建/测试缓存（失败不缓存，
  `-Filter`/`-UpdateDigests` 永远真跑）；`-Shards N` 并行测试不改变验收口径。
  **不得把 size 档写成已减半；脚本源码减半已合入**（`88165cd`/`6590f11`，四项
  5,636 行/203,676 B → 2,717 行/99,734 B，保留 48.2% 行/49.0% 字节），**但不得
  说成代码量减半**（纯代码行 4,744→2,698 −43.1%，注释 572→19、空行 320→0、
  2 空格缩进）。
- 不把 PowerShell stage0/编解码、MSVC/UCRT 库目录、预编译 seed stage0 或仍存在
  的内部 int 桥（`llvm_shim` handle 表/状态块、`abi_bridge.vel`、`vela_mem_*`
  int 地址、`std.sys` 的 x64 int 指针 ABI）说成已清除；不把编译器侧 typed
  `llvm_sys`（12 句柄 + 129 私有 LLVM-C extern + 129 typed 包装）/92 个
  `vshim_*`（87 `pub`）与 std 的 47 个 `sys/windows.vel` extern 说成成熟 FFI 设计。
- 明确区分：**基线实测 / 已完成 / 进行中（task-36、task-25、task-19）/ 未完成
  （task-38、task-39 剩余）/ backlog（task-15）/ 下一步 / 目标 / 未测量**。
  引用原始证据（`RUNTIME_SELFHOST.zh-CN.md`、`compiler/bootstrap/README.md`、
  `PERFORMANCE_SAFETY_BASELINE.md`、`PERFORMANCE_ARENA_BASELINE.md` 等）与确切
  commit。
