# Vela

Vela 是一门自举的系统级编程语言：显式静态类型、花括号语法、基于 arena 的运行时、无垃圾回收。编译器本身用 Vela 编写。**唯一原生代码生成后端是 LLVM**；编译器另带一个共享前端的解释器，用于直接运行和差分测试。

> **状态：原型阶段 / 正在进行破坏性的语言重设计。** 当前基线 main `2d84e00`（2026-12-29）：P0 完全自举收口（C/C++ 跟踪源 0、`runtime/` 删除、C 运行时导出 0、Vela 工具链、单一可复现 seed）与 Rust 风格目录结构已完成；编译器是 `compiler/vela.pkg` 的 8 包、38 模块 workspace（fixpoint 51,378,068 bytes、全量 462/0、checkrepo ok 1,056 tracked files）。但语言/工具链**仍非生产成熟**：task-36 仍 in_progress，task-25（完整内存/借用模型）、task-38（`std.sync`/`std.thread` 重做）、task-39（内存行为/base64 O(n²)）、task-40（完整语言设计基线）均开放；在 task-25 完成前不得声称比 Rust 安全或生产成熟。语言表面正在从第一性原理重新设计，见 [docs/REDESIGN.zh-CN.md](docs/REDESIGN.zh-CN.md)。旧的原型语法和 C 后端不提供兼容承诺。

## 快速开始

环境：Windows、Windows PowerShell（stage0 启动器与 bootstrap 种子的 gzip 编解码）、固定版本的 LLVM 23.1.1 包，以及 Visual Studio C++ 工具集——只用其 MSVC/UCRT 库目录（`libcmt.lib` 等，`lld-link` 链接程序需要）。仓库里没有 C 源：编译器的 LLVM-C 桥是 `compiler/pkgs/llvm_shim` 包（手写 Vela；`src/llvm_c.vel` 集中 130 个 `unsafe extern c def`：123 个 LLVM-C + 7 个 `vela_*` 原始内存 helper，driver 另有 `_exit` 1 个），运行时语义已全部由编译器生成 LLVM IR，C 运行时导出为 0；编译器引导是原生二进制种子。不调用 C 编译器，也不需要开发者命令提示符或 `vcvars64.bat`：生成的链接批处理自行从已安装的 MSVC 工具集与 Windows SDK 目录填入 `LIB`。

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
#   build\build.exe -Dev              单代开发快路径（163s vs 全量 ~5.5min；非验收门禁）
#   build\build.exe -Shards N         全量回归分 N 个并行 shard（6 shard 全量 487/0 约 136s，串行约 496s）
#   环境 VELA_NO_OPT=1 配合 -Dev/-TestOnly：仅开发用，跳过 O2（产物未优化，不能用于验收）
#   -Fast、-Filter text、-UpdateDigests、-Quiet、-Report path

# 直接解释运行，或编译为原生可执行文件。示例索引见 examples/README.md。
.\build\vela.exe run   examples\ledger\main.vel
.\build\vela.exe build examples\ledger\main.vel
.\examples\ledger\main.exe

# 完整回归（包含 LLVM IR 不动点自举）。
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Tests
```

运行需要的依赖（`LLVM-C.dll`）和编译器可执行文件都在 `build/`。构建、测试驱动与仓库卫生检查逻辑已全部是 Vela：`tools/build.vel`（构建、不动点、种子重打包、测试驱动）、`tests/run_tests.vel`（回归）、`tools/check-repository.vel`（卫生门禁）。PowerShell 只保留薄包装或可选助手：`tools/build.ps1` 恢复种子并启动 Vela 驱动，`tools/seed.ps1` 是 gzip 编解码，`tests/run.ps1` 与 `tools/check-repository.ps1` 转发给 Vela 工具，`tools/fetch-llvm.ps1` 是可选的 LLVM 下载脚本。`-Dev` 是单代开发快路径：seed 解压 → 构建包工具 → check 编译器 workspace → 一次自编译 → 晋升 `build/vela.exe`，跳过 stage2 IR、LLVM IR fixpoint、seed 重打包与包构建冒烟；实测 163s，产物与已验证 `2d84e00` stage2 字节一致（SHA-256 `CF9F1F5C...`）。**它不是验收门禁**——验收仍须完整构建 + fixpoint + seed 重打包 + 全量测试。

除压缩的原生编译器种子外构建产物不入库；构建/测试 scratch 在 ignored 的仓内临时目录。种子的 sha256、来源与可复现的重生成步骤记录在 [compiler/bootstrap/README.md](compiler/bootstrap/README.md)。管线与目录职责见 [docs/ARCHITECTURE.zh-CN.md](docs/ARCHITECTURE.zh-CN.md)。

## 目录结构

```text
compiler/
  vela.pkg / vela.lock workspace 清单与锁（8 个包）
  pkgs/<pkg>/src/      Vela 编译器（core、lexer、syntax、sema、interp、
                       llvm_shim（Vela LLVM-C 桥，llvm_c.vel 集中原始 extern）、
                       llvm_backend、driver；真实 import/pub，无拼接）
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
                       extern）；不放示例、演示或产物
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
库目录、预编译 seed、Windows-only/LLVM-C ABI）不是“已清除”。标准库现状：47 个
`unsafe extern c def` 全部集中在 `std.sys.windows`（`net`/`mem`/`sync`/`thread`/
`fs` 业务模块 0 extern、无 unsafe），`std.sys` 是安全 typed 门面但仍是 std 模块、
Windows-only、不是独立 `vela.pkg` 包；`std.mem` 仍是 raw-address 底层；`std.sync`
的 channel 仍是 `int` token、`Mutex`/`Condvar` 是 Copy typed handle 且公开
`to_word`/`from_word`（不安全），`std.thread` 仅 `(int) -> None` 单字入口
（task-38）；完整内存/借用模型仍待 task-25。审计与差距是缺口清单，不是成熟度或
完成声明。
