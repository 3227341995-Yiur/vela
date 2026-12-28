# Vela

Vela 是一门自举的系统级编程语言：显式静态类型、花括号语法、基于 arena 的运行时、无垃圾回收。编译器本身用 Vela 编写。**唯一原生代码生成后端是 LLVM**；编译器另带一个共享前端的解释器，用于直接运行和差分测试。

> **状态：原型阶段 / 正在进行破坏性的语言重设计。** 当前仓库已完成目录架构与原生后端的收敛。语言表面正在从第一性原理重新设计，见 [docs/REDESIGN.zh-CN.md](docs/REDESIGN.zh-CN.md)。旧的原型语法和 C 后端不提供兼容承诺。

## 快速开始

环境：Windows、Windows PowerShell（stage0 启动器与 bootstrap 种子的 gzip 编解码）、固定版本的 LLVM 23.1.1 包，以及在 `runtime/vela_llvm_shim.c` 仍是唯一 C 源期间用于编译 LLVM-C shim 对象的 Visual Studio C++ 工具集——**只用于 shim**。不需要开发者命令提示符：构建驱动以绝对路径调用 `cl.exe` 并显式传入 include 目录；链接所需的 C 运行时与 SDK 库由生成的链接批处理自行发现并填入 `LIB`。链接和构建普通程序从不调用 `cl.exe` 或 `vcvars64.bat`。运行时语义全部由编译器生成 LLVM IR，C 运行时导出为 0；编译器引导是原生二进制种子。

```powershell
# 一次性：在 checkout 同级目录下载并解压 LLVM 23.1.1。
powershell -ExecutionPolicy Bypass -File tools\fetch-llvm.ps1

# 构建：stage0 启动器（解压种子并编译 tools/build.vel）-> Vela 构建驱动
# （LLVM-C shim 对象、源码链接器、自举编译器、LLVM IR 不动点、包工具、lexer）。
# 没有生成的 C 编译器，也没有 cl.exe 引导步骤。
powershell -ExecutionPolicy Bypass -File tools\build.ps1

# 驱动本身是 Vela 程序（build\build.exe），开关：
#   build\build.exe -RegenerateSeed   把通过不动点的第二代重新打包为种子
#   build\build.exe -Tests            构建后跑完整回归
#   build\build.exe -TestOnly         不重建，直接用 build\vela.exe 跑回归
#   -Fast、-Filter text、-UpdateDigests、-Quiet、-Report path

# 直接解释运行，或编译为原生可执行文件。示例索引见 examples/README.md。
.\build\vela.exe run   examples\ledger\main.vel
.\build\vela.exe build examples\ledger\main.vel
.\examples\ledger\main.exe

# 完整回归（包含 LLVM IR 不动点自举）。
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Tests
```

运行需要的依赖（`LLVM-C.dll`、shim 对象）和编译器可执行文件都在 `build/`。构建、测试驱动与仓库卫生检查逻辑已全部是 Vela：`tools/build.vel`（构建、不动点、种子重打包、测试驱动）、`tests/run_tests.vel`（回归）、`tools/check-repository.vel`（卫生门禁）。PowerShell 只保留薄包装或可选助手：`tools/build.ps1` 恢复种子并启动 Vela 驱动，`tools/seed.ps1` 是 gzip 编解码，`tests/run.ps1` 与 `tools/check-repository.ps1` 转发给 Vela 工具，`tools/fetch-llvm.ps1` 是可选的 LLVM 下载脚本，`tools/gen-shim-decls.ps1` 从 shim 头文件生成 `compiler/src/llvm_shim.vel`。

除压缩的原生编译器种子外构建产物不入库；构建/测试 scratch 在 ignored 的仓内临时目录。种子的 sha256、来源与可复现的重生成步骤记录在 [compiler/bootstrap/README.md](compiler/bootstrap/README.md)。管线与目录职责见 [docs/ARCHITECTURE.zh-CN.md](docs/ARCHITECTURE.zh-CN.md)。

## 目录结构

```text
compiler/
  src/                 Vela 编译器：lexer、parser、resolver、checker、
                       interpreter、LLVM 后端、driver 和诊断
  bootstrap/vela-seed.exe.gz
                       入库的原生 bootstrap 种子：由本仓库 LLVM 后端口从 Vela 源码
                       生成的 Vela 编译器可执行文件（gzip 压缩，只用于引导，
                       构建时解压到 build/vela.exe）
  bootstrap/README.md  种子记录：sha256、来源、可复现的重生成步骤
runtime/               LLVM-C shim（唯一剩余 C 源；运行时语义由编译器生成 LLVM IR，0 C 运行时导出）
library/
  std/src/
    <module>/mod.vel   std.* 模块：bytes、encoding、fs、io、math、mem、net、
                       path、str、sync、test、thread、time；不放示例、演示或产物
examples/              可运行的展示程序（模块、泛型、文本/IO、异步、原生线程）；
                       索引见 examples/README.md
benchmarks/            运行时基准程序与驱动
tests/
  manifest.txt         所有回归用例及其模式
  run_tests.vel        用 Vela 编写的测试运行器
  cases/               测试语料（core、llvm、modules、probes）
  golden/              期望输出与 lexer/parser digest 锁
tools/                 Vela 构建驱动（build.vel）、源码链接器、仓库卫生检查
                       （check-repository.vel）、包工具源码（vela-pkg.vel）；薄
                       PowerShell stage0 包装（build.ps1、seed.ps1、
                       check-repository.ps1；tests/run.ps1 在 tests/ 下）与可选
                       助手（fetch-llvm.ps1、gen-shim-decls.ps1）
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
[运行时自举审计](docs/RUNTIME_SELFHOST.zh-CN.md)。当前运行时仍大量依赖自研 C
实现，尚未达到完全自举；审计列出缺口和迁移顺序，不是完成声明。
