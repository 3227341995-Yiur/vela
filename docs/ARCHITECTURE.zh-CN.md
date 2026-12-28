# Vela 架构

本文描述**当前代码树**的真实结构。它不记录历史方案，也不把计划写成已完成功能。语言表面的下一版设计见 [REDESIGN.zh-CN.md](REDESIGN.zh-CN.md)。

## 1. 全局约束

1. **编译器用 Vela 写成。** 编译器引导是原生二进制种子——本仓库 LLVM 后端口从 Vela 源码生成的 Vela 编译器可执行文件（`compiler/bootstrap/vela-seed.exe.gz`）。C 只用于很小的运行时/LLVM shim 对象。
2. **唯一原生后端是 LLVM。** 语法树经前端检查后，由 `llvm_backend.vel` 构建模块，先对模块运行 LLVM 默认 O2 管线（`vshim_optimize_module`），再由进程内 libLLVM 生成目标文件并调用 `lld-link`。仓库里不再有 C 代码生成器、`emit-c` 或 `build-c`。
3. **一个前端，两个执行器。** 解释器用于直接执行与差分测试；原生代码由 LLVM 后端生成。两者共享词法、语法、名字解析和类型检查。
4. **构建产物与源码分离。** 所有生成物进入 `build/`（以及被忽略的 `tests/.work/`）；唯一入库的二进制资产是压缩的原生引导种子 `compiler/bootstrap/vela-seed.exe.gz`；生成的 C 引导编译器（`vela.c`）和 old-emitter C 路径已退役。
5. **单一事实来源。** LLVM shim 的 Vela 声明从 `runtime/vela_llvm_shim.h` 生成并校验；测试用例由 `tests/manifest.txt` 列出；测试期望在 `tests/golden/`。

## 2. 目录

```text
compiler/
  src/
    lexer.vel          词法分析器（也包含独立 lexer 的入口）
    state.vel          编译器共享常量、AST 节点布局、类型打包
    parser.vel         语法分析
    generics.vel       泛型模板收集、trait/impl 校验、类型替换与单态化
    resolver.vel       名字解析、类型与结构布局
    checker.vel        语义检查与诊断
    interpreter.vel    树遍历解释器
    type_info.vel      与后端无关的表达式/参数类型查询
    llvm_shim.vel      自动生成的 libLLVM C API 声明
    llvm_backend.vel   唯一的原生代码生成器
    dump.vel           AST / 诊断转储
    driver.vel         命令入口、模块装载、构建驱动
  bootstrap/
    vela-seed.exe.gz   原生引导种子：gzip 压缩的 Vela 编译器可执行文件
                       （由本仓库 LLVM 后端口从 Vela 源码生成，不是 C 后端）
runtime/
  vela_runtime.h       shim 使用的 `vela_str` C ABI 与 `vela_str_lit`（37 行）
  vela_llvm_runtime.c  空迁移占位对象（0 导出；运行时语义全部生成 LLVM IR）
  vela_llvm_shim.c/.h  编译器使用的 libLLVM 标量 C 接口（LLVM-C/CRT 边界）
library/std/src/
  <module>/mod.vel     Vela 标准库包（std.*；bytes、collections、encoding、fs、
                       io、math、mem、net、path、str、sync、test、thread、time）；
                       只放库代码；collections 是第一个泛型标准库模块
examples/              可运行示例（标准库演示与独立程序，不再嵌套在库目录）
benchmarks/            运行时基准、C++ 对照与驱动
tests/
  manifest.txt         一行一个用例：模式、名字、路径
  run_tests.vel        用 Vela 编写的测试运行器
  cases/               core、generics、llvm、modules、probes 语料
  golden/              .out/.err 期望与 lexer/parser digest 锁
tools/
  build.ps1            构建、自举、IR 不动点与可选全量测试
  fetch-llvm.ps1       下载固定版本 LLVM
  link-compiler.vel    构建期把 compiler/src 拼成单个编译器源文件
  gen-shim-decls.ps1   从 C 头文件生成并检查 llvm_shim.vel
  check-repository.ps1 仓库卫生检查
docs/                  架构、重设计、路线图
build/                 生成物（已忽略）
```

## 3. 编译管线

### 3.1 解释路径

```text
source files
  -> lexer.vel
  -> parser.vel
  -> generics.vel (单态化；无泛型声明时快路径返回)
  -> resolver.vel + checker.vel
  -> interpreter.vel
  -> result
```

### 3.2 原生路径

```text
source files
  -> lexer -> parser -> generics -> resolver -> checker
  -> llvm_backend.vel (in-process libLLVM)
  -> LLVM default<O2> 管线优化模块（校验前后检查仍在）
  -> build/*.obj (linker scratch is under %TEMP%/vela-build)
  -> lld-link + runtime object (+ compiler shim when the program uses libLLVM)
  -> native executable beside the source
```

`build` 是唯一原生构建命令。它和 `emit-llvm` 都在模块构建后运行同一套 LLVM `default<O2>` 优化；`emit-llvm` 输出的是优化后的 IR，供检查使用。前端发出的越界/溢出/窄化检查是显式控制流，优化只能删除可证明恒真的检查。不存在 C 后端或后备构建路径。

`generics.vel` 在 resolver 之前把 `def`/`struct` 模板按显式类型实参克隆成普通
声明，并把 `trait`/`impl` 约束校验与 `T.method(...)` 分派改写完成；后续各阶段
只看到单态化的程序。设计与缺口见 [GENERICS.zh-CN.md](GENERICS.zh-CN.md)。

### 3.3 模块系统现状

Vela 还没有完成的用户级模块系统。为了自举，`tools/link-compiler.vel` 把 `compiler/src` 的各部件按依赖顺序拼成 `build/compiler.vel`（不提交）。这是**编译器构建工具**，不是库系统设计。标准库模块由 `driver.vel` 的模块装载器解析，并显式使用 `std.` 命名空间（如 `import std.str as str`、`import std.net as net`）；只有带该前缀的名字才在标准库根查找（`VELA_STD` 覆盖，或从根程序目录向上找到的 `library/std/src/`），裸模块名只查导入者同目录，不会隐式落进标准库。参数、可见性、命名空间隔离仍将随 0.2 重设计一并处理。

## 4. 自举与标记

`compiler/bootstrap/vela-seed.exe.gz` 是已检入的原生编译器二进制种子：本仓库自己的 LLVM 后端口从 Vela 编译器源码生成的 Vela 编译器可执行文件（生成或使用它都不涉及 C 代码生成器或生成的 C 编译器）。它以 gzip 压缩形式入库（2,511,189 字节；0 C 运行时导出、37 行 `vela_runtime.h`），只负责让全新 checkout 启动；`build/vela.exe` 每次构建都由源码重新产生。

`tools/build.ps1` 的顺序：

1. 编译 `runtime/vela_llvm_shim.c`（LLVM-C/CRT 边界）与空的 `runtime/vela_llvm_runtime.c` 占位对象；
2. 解压原生引导种子到 `build/vela.exe`（没有 C 编译器引导步骤）；
3. 用 `build/vela.exe` 构建 `tools/link-compiler.vel`；
4. 链接 `compiler/src`，生成 `build/compiler.vel`；
5. 用 bootstrap 编译器检查并编译它，得到第二代编译器；
6. 两代编译器各自对 `build/compiler.vel` 生成 LLVM IR，逐字节比较；
7. 把第二代复制为 `build/vela.exe`；加 `-RegenerateSeed` 时把第二代重新压缩写回 `compiler/bootstrap/vela-seed.exe.gz`（刷新入库种子资产的唯一方式）。

LLVM-C.dll 和 shim/空运行时占位对象放在 `build/vela.exe` 旁边。C 编译器只用于编译 LLVM-C shim（与空占位对象），不再参与编译器引导，也不实现任何 Vela 运行时语义。编译器把对象/IR scratch 写到 `build/tmp`（测试时 `tests/.work/tmp`）：脚本显式创建该目录并把 `TEMP`/`TMP` 指过去，不依赖系统 TEMP 的残留或写权限。

## 5. 测试

- `tests/manifest.txt` 是唯一样本清单。模式：`run`（LLVM 编译并执行，且解释器输出一致）、`native`（只编译执行，用于宿主 FFI）、`interpret`、`refuse`、`refuse-interp`、`panic`、`ok`、`dumps`（lexer+parser digest）、`lex`、`parse`、`fixpoint`。
- `tests/run_tests.vel` 是测试运行器；`tests/run.ps1` 仅设置绝对 `VELA_SELF`、准备 `tests/.work/` 并转发参数。
- `tests/cases/probes` 是测试输入；原来的 C 后端研究脚本与独立 safety 探针已删除。
- `tests/golden/digests.txt` 只锁定 lexer/parser 输出；由 `tests/run.ps1 -UpdateDigests` 以只跑 digest 的模式显式更新，不会写入 `.out/.err` 期望。

## 6. 工具边界

`tools/build.ps1`、`fetch-llvm.ps1`、`link-compiler.vel`、`gen-shim-decls.ps1`、`check-repository.ps1` 是仓库长期维护的脚本。编辑器插件、GUI/IDE 演示、一次性探针、历史计划文档与第二套后端已移出本树。`check-repository.ps1` 检查被跟踪/未跟踪的大文件和明显不应入库的文件。

## 7. 下一版要动的边界

当前编译器仍有 0.1 原型留下的心智负担：`+` 重载字符串、`f"..."` 在词法阶段改写、`print` 变参内建函数、`async/await` 与 `errdefer` 等特殊语法。这些问题不在目录层解决，而属于 [REDESIGN.zh-CN.md](REDESIGN.zh-CN.md) 的语言层范围。`parallel for` 与 `pure` 已从词法器、解析器、检查器、运行时和后端中整套移除，bootstrap seed 也已重生成。
