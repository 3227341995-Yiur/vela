# Vela

Vela 是一门自举的系统级编程语言：显式静态类型、花括号语法、基于 arena 的运行时、无垃圾回收。编译器本身用 Vela 编写。**唯一原生代码生成后端是 LLVM**；编译器另带一个共享前端的解释器，用于直接运行和差分测试。

> **状态：原型阶段 / 正在进行破坏性的语言重设计。** 当前基线 main `6590f11`（2026-12-30）：P0 完全自举收口（C/C++ 跟踪源 0、`runtime/` 删除、C 运行时导出 0、Vela 工具链、单一可复现 seed）与 Rust 风格目录结构已完成；编译器是 `compiler/vela.pkg` 的 9 包、40 库模块 workspace（fixpoint 54,736,467 bytes、全量 570/0（1,010 captures）、checkrepo ok 1,281 tracked files）。工具链二进制默认走 `oz` size 档（compiler 4,976,128 字节、seed 1,767,303 字节；**二进制未减半**，分别 −40.85%/−35.03%；vela-pkg.exe 345,600 字节），构建/测试有仅用 Vela 实现的内容哈希缓存（热实测（`team/scripts-core` 分支）`build.exe -Quiet` 0.78–1.1s、热全量测试 1.0s；真实全量 570/0、1,010 captures）；脚本源码已减半并合入（`88165cd`/`6590f11`：四项 5,636 行/203,676 B → 2,717 行/99,734 B，48.2% 行/49.0% 字节；非代码量减半：纯代码行 4,744→2,698 −43.1%，注释 572→19、空行 320→0、2 空格缩进）。但语言/工具链**仍非生产成熟**：task-36 仍 in_progress；task-25（完整内存/安全引用模型）in_progress，安全引用第一、第二切片已合入（第二切片 de21926：返回引用+单输入生命周期省略、重借用、复合赋值、通过引用调方法），但仍保守且远未完整——无 NLL、显式生命周期、引用字段/聚合、切片、`Drop`、provenance；task-38（`std.sync`/`std.thread` 重做）、task-39（内存行为与 stdlib 线性化，第一切片已落）开放；task-19（构建/测试提速）进行中；task-40 语言设计基线已交付（`7a21b21`）。在 task-25 完成前不得声称内存安全、比 Rust 安全或生产成熟。语言表面正在从第一性原理重新设计，见 [docs/REDESIGN.zh-CN.md](docs/REDESIGN.zh-CN.md)。旧的原型语法和 C 后端不提供兼容承诺。

## 快速开始

环境：Windows、Windows PowerShell（stage0 启动器与 bootstrap 种子的 gzip 编解码）、固定版本的 LLVM 23.1.1 包，以及 Visual Studio C++ 工具集——只用其 MSVC/UCRT 库目录（`libcmt.lib` 等，`lld-link` 链接程序需要）。仓库里没有 C 源：编译器的 typed LLVM-C 绑定是 `compiler/pkgs/llvm_sys` 包（12 个 opaque 句柄类型、129 个按 LLVM 23.1.1 头文件核对的私有 `unsafe extern c def`、129 个 typed `pub unsafe def llvm_c_*` 包装，另有 7 个 `vela_*` 原始内存 helper 在 `vela_mem.vel`）；`compiler/pkgs/llvm_shim` 包是 Vela 适配层（92 个 `unsafe def vshim_*`，`abi_bridge.vel` 是 shim 内部 int 句柄/状态块 ↔ typed 句柄的唯一转换层），driver 另有 1 个私有 `_exit` extern。运行时语义已全部由编译器生成 LLVM IR，C 运行时导出为 0；编译器引导是原生二进制种子。不调用 C 编译器，也不需要开发者命令提示符或 `vcvars64.bat`：生成的链接批处理自行从已安装的 MSVC 工具集与 Windows SDK 目录填入 `LIB`。

```powershell
# 一次性：在 checkout 同级目录下载并解压 LLVM 23.1.1。
powershell -ExecutionPolicy Bypass -File tools\fetch-llvm.ps1

# 构建：stage0 启动器（解压种子并编译 tools/build.vel）-> Vela 构建驱动
# （源码链接器、自举编译器、LLVM IR 不动点、包工具、lexer）。
# 没有 C 编译器、shim 对象或 cl.exe 步骤。
powershell -ExecutionPolicy Bypass -File tools\build.ps1

# 驱动本身是 Vela 程序（build\build.exe），开关：
#   build\build.exe -RegenerateSeed   把通过不动点的第二代重新打包为种子
#   build\build.exe -Tests            构建后跑完整回归
#   build\build.exe -TestOnly         不重建，直接用 build\vela.exe 跑回归
#   build\build.exe -Dev              单代开发快路径（size 档实测 163s → 88s；非验收门禁）
#   build\build.exe -Shards N         全量回归分 N 个并行 shard（6 shard 全量 570/0；热实测 `build.exe -Quiet` 0.78–1.1s，
#                                      冷全量约 136–181s，串行约 500s）
#   环境 VELA_NO_OPT=1 配合 -Dev/-TestOnly：仅开发用，跳过 O2（产物未优化，不能用于验收；
#                                      未优化编译器解析大型源会栈溢出，测试验收必须用正常 O2 编译器）
#   环境 VELA_SIZE_OPT=oz|os|off：工具链二进制（compiler/vela、vela-pkg、build.exe、
#                                      run_tests、check-repository）的优化档，默认 oz；用户 `vela build/run` 仍默认 O2
#   环境 VELA_NO_CACHE=1：绕过 build/cache 下内容哈希的构建/测试缓存
#   -Fast、-Filter text、-UpdateDigests、-Quiet、-Report path
#   （-UpdateDigests/-Filter 仍串行；shard 按 path hash 分片，fixpoint 独占最后 shard）

# 直接解释运行，或编译为原生可执行文件。示例索引见 examples/README.md。
.\build\vela.exe run   examples\ledger\main.vel
.\build\vela.exe build examples\ledger\main.vel
.\examples\ledger\main.exe

# 完整回归（包含 LLVM IR 不动点自举）。
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Tests
```

运行需要的依赖（`LLVM-C.dll`）和编译器可执行文件都在 `build/`。构建、测试驱动与仓库卫生检查逻辑已全部是 Vela：`tools/build.vel`（构建、不动点、种子重打包、测试驱动）、`tests/run_tests.vel`（回归）、`tools/check-repository.vel`（卫生门禁）。PowerShell 只保留薄包装或可选助手：`tools/build.ps1` 恢复种子并启动 Vela 驱动，`tools/seed.ps1` 是 gzip 编解码，`tests/run.ps1` 与 `tools/check-repository.ps1` 转发给 Vela 工具，`tools/fetch-llvm.ps1` 是可选的 LLVM 下载脚本。`-Dev` 是单代开发快路径：seed 解压 → 构建包工具 → check 编译器 workspace → 一次自编译 → 晋升 `build/vela.exe`，跳过 stage2 IR、LLVM IR fixpoint、seed 重打包与包构建冒烟；size 档实测 163s → 88s（O2 时 82s、97s，热机 56s 等为历史，随条件变化）。`VELA_NO_OPT=1` 配 `-Dev`/`-TestOnly` 跳过 O2 仅限 dev（输出未优化，不能用于验收；未优化编译器解析大型源会栈溢出）。`VELA_SIZE_OPT=oz|os|off` 选择工具链优化档（默认 `oz`：`default<O2>` 加每函数 `optsize`/`minsize`、除 `main` 外 internal linkage、`globaldce`、两遍 `iroutliner`；用户 `vela build/run` 输出与 `-Dev` 自编译仍为 O2）。size 档全量 570/0（1,010 captures）、fixpoint 54,736,467 字节一致、seed 可复现、checkrepo ok（1,281 tracked）；构建耗时代价明显（完整稳态构建约 428s，过渡期约 498s；原 O2 约 276s；`-Dev` 88s）。`-Shards N` 按 path hash 分片并行跑全量测试（6 shards 全量 570/0；冷全量约 136–181s；fixpoint 独占最后 shard、每 shard 独立 capture/summary/`.done`；`-UpdateDigests`/`-Filter` 仍串行）。**开发快路径不是验收门禁**——验收仍须完整构建 + fixpoint + seed 重打包 + 正常 O2 编译器的全量测试。

**构建/测试缓存（仅 Vela 实现，`f777fa3` 合入，位于 `tools/build.vel`）。** 缓存放在 `build/cache`，用 64 位 FNV 双哈希做内容指纹；键包含 `VELA_NO_OPT`/`VELA_STD`/`VELA_SELF`/生效的 `VELA_SIZE_OPT` 档等输入；失败不缓存；`-Filter`/`-UpdateDigests` 永远真跑；`VELA_NO_CACHE=1` 绕过。没有用其他语言实现。热实测（`team/scripts-core` 分支，脚本重构后，含并行负载波动）：`build\build.exe -Quiet` 0.78–1.1s、热全量测试 1.0s；经未改动的 PowerShell stage0 `tools\build.ps1 -Quiet` 热全量构建 3.3s（**未达 100×/2.5s**；瓶颈是 inflate seed 0.46s、用 seed 重编译 `build.vel` 约 1.5–2s、缓存命中约 0.8–1.1s、PowerShell 启动/复制 DLL；没有把构建逻辑塞进 PowerShell）。此前 `92714b4` 的 0.56s/0.76s/1.10s 与 2.79–4.13s 约 80–95× 为历史。真实全量两次均为 570/0（1,010 captures）。

除压缩的原生编译器种子外构建产物不入库；构建/测试 scratch 在 ignored 的仓内临时目录。种子的 sha256、来源与可复现的重生成步骤记录在 [compiler/bootstrap/README.md](compiler/bootstrap/README.md)。管线与目录职责见 [docs/ARCHITECTURE.zh-CN.md](docs/ARCHITECTURE.zh-CN.md)。

## 目录结构

```text
compiler/
  vela.pkg / vela.lock workspace 清单与锁（9 个包）
  pkgs/<pkg>/src/      Vela 编译器（core、lexer、syntax、sema、interp、
                       llvm_shim（Vela LLVM-C 适配层，abi_bridge.vel 是内部
                       int 句柄 ↔ typed 句柄的唯一转换层）、llvm_sys（12 个
                       opaque 句柄类型 + 129 个私有 typed LLVM-C extern +
                       vela_mem.vel）、llvm_backend、driver；真实 import/pub，
                       无拼接）
  bootstrap/vela-seed.exe.gz
                       入库的原生 bootstrap 种子：由本仓库 LLVM 后端口从 Vela 源码
                       生成的 Vela 编译器可执行文件（gzip 压缩，只用于引导，
                       构建时解压到 build/vela.exe）
  bootstrap/README.md  种子记录：sha256、来源、可复现的重生成步骤
library/
  std/src/
    <module>/mod.vel   std.* 模块：bytes、collections、encoding、fmt、fs、io、
                       iter、math、mem、net、path、str、sync、sys、test、text、
                       thread、time；sys 是 OS/PAL 边界（windows.vel 集中 47 个
                       extern）；std.mem 裸地址操作与 std.bytes 裸访问是
                       `unsafe def`，Buffer 为 move-only，Channel 是不透明
                       typed handle 且 codec 为 unsafe；不放示例、演示或产物
examples/              可运行的展示程序（模块、泛型、文本/IO、异步、原生线程）；
                       索引见 examples/README.md
benches/            运行时基准程序与驱动
tests/
  manifest.txt         所有回归用例及其模式
  run_tests.vel        用 Vela 编写的测试运行器
  cases/               测试语料（core、llvm、modules、probes）
  golden/              期望输出与 lexer/parser digest 锁
tools/                 Vela 构建驱动（build.vel）、仓库卫生检查
                       （check-repository.vel）、包工具源码（vela-pkg.vel）；薄
                       PowerShell stage0 包装（build.ps1、seed.ps1、
                       check-repository.ps1；tests/run.ps1 在 tests/ 下）与可选的
                       fetch-llvm.ps1 助手；`link-compiler.vel` 已删除
docs/                  架构、重设计、路线图（英文 + 中文）
build/                 构建产物（已忽略）
```

## 设计目标

目标如下，但都只是**待验证目标，不是既成事实**：

- 对齐 Python 的便捷上手性，语法简单、好用好学；
- 运行时性能优于 C++；
- 内存与类型安全性至少对齐 Rust；
- 高并发、低延迟、低内存占用；
- 编译速度目标为 Rust 的 100 倍。

当前状态和统一的测量协议见 [docs/ROADMAP.zh-CN.md](docs/ROADMAP.zh-CN.md)。

下一版语言**保留** `async/await`、字符串 `+`/`+=` 与 `f"..."` 插值、`print`、`elif`、`pass`、解构和 `errdefer` 这些 Python 风格便利写法，但把它们分散的编译器特判重做为统一的类型系统、trait 格式化、类型化异步运行时和标准库接口。完整提案见 [docs/REDESIGN.zh-CN.md](docs/REDESIGN.zh-CN.md)，逐项结论见[全语言设计审计](docs/LANGUAGE_AUDIT.zh-CN.md)。

## 文档

- [架构](docs/ARCHITECTURE.zh-CN.md) · [English](docs/ARCHITECTURE.md)
- [语言重设计（RFC）](docs/REDESIGN.zh-CN.md) · [English](docs/REDESIGN.md)
- [便利语法：链式比较与条件表达式](docs/CONVENIENCE_SYNTAX.zh-CN.md) · [English](docs/CONVENIENCE_SYNTAX.md)
- [全语言设计审计](docs/LANGUAGE_AUDIT.zh-CN.md)
- [泛型与 trait 约束（第一切片）](docs/GENERICS.zh-CN.md)
- [路线图与测量目标](docs/ROADMAP.zh-CN.md) · [English](docs/ROADMAP.md)
- [贡献指南](CONTRIBUTING.md)

标准库与自举边界必须按事实看：[标准库成熟度审计](docs/STD_AUDIT.zh-CN.md)、
[运行时自举审计](docs/RUNTIME_SELFHOST.zh-CN.md)。P0 完全自举收口已完成：C/C++
跟踪源 0、`runtime/` 删除、C 运行时导出 0、构建/测试/检查逻辑在 Vela、唯一预编译
seed 可复现；剩余边界（FFI/OS ABI、PowerShell stage0 与 gzip 编解码、MSVC/UCRT
库目录、预编译 seed、Windows-only/LLVM-C ABI）不是“已清除”。编译器侧 typed
`llvm_sys` 第一切片已落（129 个 LLVM-C extern 全部 typed、独立包、模块私有
extern），但 `llvm_shim` 内部 int 句柄表/状态块、`abi_bridge.vel`、7 个
`vela_mem_*` int 地址与 `std.sys` 的 47 个 extern 仍是 x64 int 指针 ABI（I-06/
I-07 完整项未完成）。标准库现状：47 个 `unsafe extern c def` 全部集中在
`std.sys.windows`（业务模块 0 extern）；safety-api 后 `std.mem` 的
`block/release/load_i64/store_i64/load_byte/store_byte/copy/fill` 与对应 8 个
`std.sys.mem_*`、`std.bytes` 的 `text_at/store_text/load_u8/store_u8/append_bytes`、
`std.sync` 的 `channel_to_word/from_word`、mutex/condvar codec、
`channel_free/mutex_free/condvar_free`、`mutex_unlock`、`condvar_wait`、
`thread.join`、`net.shutdown` 改为 `unsafe def`；`Buffer` 为 move-only；
`Channel` 是不透明 typed handle（私有 int raw、无安全 codec、invalid 安全返回
错误）；`mutex_lock`、wake、`spawn`、`close_socket` 仍安全。安全代码因此不能直接
触达裸地址或伪造句柄，但 unsafe 内部仍无运行期边界/悬垂/double-free/数据竞争
检查；`Mutex`/`Condvar`/`Channel`/`Thread` 仍无 RAII/Drop/guard、`Mutex<T>`+
poisoning、Send/Sync、泛型通道、typed thread spawn、M:N（task-38 未完成）。
内存安全：安全引用第一、第二切片已合入——第一切片（`c79dbc7`）含 `&T`/`&mut T`、
`&place`/`&mut place`、`*r` 读/写、引用参数、保守词法借用检查、解释器/LLVM 双路径；
第二切片（`de21926`）含返回引用+单输入生命周期省略、`&*r`/`&mut *r` 重借用、
`*r += v`、通过引用调方法（自动解引用）；共 570 checks（11 run + 42 refuse 引用用例）、
1,010 captures。但模型仍保守且**远未完整**：无 NLL/最后使用分析、无显式 `'a`
生命周期标注、无多输入引用消歧、无引用字段/聚合/闭包/全局、方法不能返回引用、无
数组/`str`/`bytes` 切片视图、无 `Drop`/部分移动、无 provenance/边界/UB 检测；
借用是根绑定粒度，typed raw pointers 仍无 provenance（task-25 in_progress）。task-25
完成前不得声称内存安全或比 Rust 安全。构建/测试提速（task-19）：仅 Vela 的内容哈希
构建/测试缓存已合入，热实测（`team/scripts-core` 分支）`build.exe -Quiet` 0.78–1.1s、
热全量测试 1.0s，经未改的 PowerShell stage0 `tools\build.ps1 -Quiet` 热全量 3.3s
（未达 100×/2.5s 目标）；size 档冷构建约 428s。**脚本源码已减半**（`88165cd`/`6590f11`）：
`tools/build.vel` 815 行/30,072 B、`tests/run_tests.vel` 406/15,167 B、
`tools/check-repository.vel` 254/10,488 B、`tools/vela-pkg.vel` 1,242/44,007 B（合计
2,717 行/99,734 B；原 5,636 行/203,676 B；48.2% 行/49.0% 字节）；**不是代码量减半**
（纯代码行 4,744→2,698 −43.1%，注释 572→19、空行 320→0、2 空格缩进）；小工具减半
受静态 CRT 地板限制。工具链 size 档（`VELA_SIZE_OPT=oz|os|off`，默认 `oz`）把 compiler
降到 4,976,128 字节、seed 降到 1,767,303 字节、vela-pkg.exe 降到 345,600 字节，但
二进制**未达减半**；硬指标仍未达成/未认证。审计与差距是缺口清单，
不是成熟度或完成声明。
