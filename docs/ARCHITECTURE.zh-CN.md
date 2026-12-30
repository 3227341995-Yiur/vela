# Vela 架构

本文描述**当前代码树**的真实结构。当前基线：main `6590f11`（2026-12-30）。它不记录历史方案，也不把计划写成已完成功能。语言表面的下一版设计见 [REDESIGN.zh-CN.md](REDESIGN.zh-CN.md)。

## 1. 全局约束

1. **编译器用 Vela 写成。** 编译器引导是原生二进制种子——本仓库 LLVM 后端口从 Vela 源码生成的 Vela 编译器可执行文件（`compiler/bootstrap/vela-seed.exe.gz`）。仓库里没有 C 源：typed LLVM-C 绑定是独立叶子包 `compiler/pkgs/llvm_sys`（`src/llvm_sys.vel`：12 个 opaque 句柄空 struct + 129 个私有 LLVM-C `unsafe extern c def`（按 LLVM 23.1.1 头文件核对；旧 130/123 计数有误；size 档为 `iroutliner` 新增 `LLVMGetFirstFunction`/`LLVMGetNextFunction`/`LLVMCountBasicBlocks`/`LLVMGetValueName2`，由 125 增至 129）+ 129 个 typed `pub unsafe def llvm_c_*` 包装；`src/vela_mem.vel`：7 个 `vela_*` 原始内存 helper）；`compiler/pkgs/llvm_shim` 是 Vela 适配层（92 个 `unsafe def vshim_*`，`abi_bridge.vel` 是内部 int 句柄/状态块 ↔ typed 句柄的唯一转换层，`sh_llvm_c_*` 129 个一调用转发）；driver 另有 `_exit` 1 个私有 extern；运行期语义全部生成 LLVM IR。
2. **唯一原生后端是 LLVM。** 语法树经前端检查后，由 `llvm_backend.vel` 构建模块，先对模块运行 LLVM 默认 O2 管线（`vshim_optimize_module`），再由进程内 libLLVM 生成目标文件并调用 `lld-link`。仓库里不再有 C 代码生成器、`emit-c` 或 `build-c`。
3. **一个前端，两个执行器。** 解释器用于直接执行与差分测试（安全引用有 `interp_ref.vel`）；原生代码由 LLVM 后端生成。两者共享词法、语法、名字解析和类型检查。
4. **构建产物与源码分离。** 所有生成物进入 `build/`（以及被忽略的 `tests/.work/`）；唯一入库的二进制资产是压缩的原生引导种子 `compiler/bootstrap/vela-seed.exe.gz`；生成的 C 引导编译器（`vela.c`）和 old-emitter C 路径已退役。
5. **单一事实来源。** LLVM-C 的原始 `unsafe extern c def` 只在 `compiler/pkgs/llvm_sys/src/llvm_sys.vel`（129 个 LLVM-C）与 `vela_mem.vel`（7 个 `vela_*` helper）；`llvm_shim` 只做 Vela 适配层；测试用例由 `tests/manifest.txt` 列出；测试期望在 `tests/golden/`。

## 2. 目录

```text
compiler/
  vela.pkg             workspace 清单（虚拟工作区，9 个成员）
  vela.lock            规范化的包图锁（已提交）
  pkgs/
    core/              core：src/state.vel（lib 根）、support.vel、modreg.vel、
                       tables.vel、type_info.vel
    lexer/             src/lexer.vel（lib）、src/main.vel（bin vela-lexer）
    syntax/            src/parser.vel（lib 根：parse_module）、parse_grammar.vel、
                       parse_base.vel（token 谓词/类型/new_node/ty_add）
    sema/              src/resolver.vel（lib 根）、generics.vel、checker.vel（根：
                       ck_module 等）、check_own.vel、check_async.vel、
                       check_helpers.vel（含借用状态 helper；安全引用检查经此）、
                       check_ptr.vel（typed raw pointer 检查/place/赋值规则）、
                       check_ref.vel（返回引用/重借用/复合赋值/引用调方法规则）
    interp/            src/interpreter.vel（根：run_main/dbg_exit）、
                       interp_exec.vel、interp_ref.vel（安全引用执行）、
                       interp_values.vel、interp_tables.vel
    llvm_sys/          src/llvm_sys.vel（12 个 opaque 句柄空 struct + 129 个私有
                       LLVM-C unsafe extern c def + 129 个 typed pub unsafe def
                       llvm_c_* 包装）、vela_mem.vel（7 个 vela_* 原始内存 helper，
                       仍 int 地址）；叶子包（无依赖）
    llvm_shim/         src/llvm_shim.vel（根）、shim_helpers.vel、abi_bridge.vel
                       （内部 int 句柄/状态块 ↔ typed 句柄的唯一转换层；sh_llvm_c_*
                       129 个一调用转发；ptr_from_int/ptr_to_int 仅此文件；
                       llvm_c.vel 已删除）
    llvm_backend/      src/llvm_backend.vel（lib 根：ll_emit_ir/ll_emit_object）、
                       lg.vel、lower_expr.vel、lower_stmt.vel、emit_misc.vel、
                       emit_async.vel、rt_async.vel、rt_support.vel、
                       rt_helpers.vel、rt_io_os.vel、ir_builder.vel（10 模块 + lg；
                       其中 lower_expr.vel 约 2,296 行是紧 SCC 例外）、
                       lower_ptr.vel（typed raw pointer lowering helper）
    driver/            src/driver.vel（lib 根）、dump.vel、pkgctx.vel、
                       src/main.vel（bin vela）
  bootstrap/
    vela-seed.exe.gz   原生引导种子：gzip 压缩的 Vela 编译器可执行文件
                       （由本仓库 LLVM 后端口从 Vela 源码生成，不是 C 后端）
library/std/src/
  <module>/mod.vel     Vela 标准库模块（std.*；bytes、collections、encoding、fmt、
                       fs、io、iter、math、mem、net、path、str、sync、sys、test、
                       text、thread、time）；只放库代码；sys 是 OS/PAL 边界
                       （windows.vel 集中 47 个 unsafe extern c）；collections 是
                       第一个泛型标准库模块；safety-api 后 std.mem 裸地址与
                       std.bytes 裸访问为 unsafe def、Buffer move-only、Channel
                       不透明 typed handle
examples/              可运行示例（标准库演示与独立程序，不再嵌套在库目录）
benches/            运行时基准（Vela 源与驱动；历史 C++ 对照结果保留在 results/）
tests/
  manifest.txt         一行一个用例：模式、名字、路径
  run_tests.vel        用 Vela 编写的测试运行器（支持 <shard> <count> 并行分片）
  cases/               core、generics、llvm、modules、probes 语料
  golden/              .out/.err 期望与 lexer/parser digest 锁
tools/
  build.vel            Vela 写的构建/自举/IR 不动点/测试驱动（-Dev、VELA_NO_OPT、
                       -Shards N 并行 shard 聚合、内容哈希构建/测试缓存
                       VELA_NO_CACHE、size 档 VELA_SIZE_OPT）
  build.ps1            仅 stage0 启动器（解压 seed、编译并运行 build.vel）
  fetch-llvm.ps1       下载固定版本 LLVM
  vela-pkg.vel         包/工作区工具（vela.pkg、vela.lock、包上下文、构建）
  check-repository.vel 仓库卫生、ABI 门禁与模块行数棘轮
  check-repository.ps1 仓库卫生检查
docs/                  架构、重设计、路线图
build/                 生成物（已忽略）
```

## 3. 编译管线

### 3.1 解释路径

```text
source files (+ imported modules)
  -> lexer  (lexer 包)
  -> syntax (parser，syntax 包)
  -> generics (sema 包；单态化；无泛型声明时快路径返回)
  -> resolver + checker (sema 包)
  -> interpreter (interp 包)
  -> result
```

### 3.2 原生路径

```text
source files (+ imported modules)
  -> lexer -> syntax -> sema (generics -> resolver -> checker)
  -> llvm_backend (in-process libLLVM；通过 llvm_shim 包)
  -> LLVM default<O2> 管线优化模块（校验前后检查仍在）
  -> build/*.obj (linker scratch is under %TEMP%/vela-build)
  -> lld-link (+ LLVM-C.lib when the loaded program text spells LLVMContextCreate)
  -> native executable beside the source
```

`build` 是唯一原生构建命令。它和 `emit-llvm` 都在模块构建后运行同一套 LLVM `default<O2>` 优化；`emit-llvm` 输出的是优化后的 IR，供检查使用。前端发出的越界/溢出/窄化检查是显式控制流，优化只能删除可证明恒真的检查。不存在 C 后端或后备构建路径。

`generics.vel` 在 resolver 之前把 `def`/`struct` 模板按显式类型实参克隆成普通
声明，并把 `trait`/`impl` 约束校验与 `T.method(...)` 分派改写完成；后续各阶段
只看到单态化的程序。设计与缺口见 [GENERICS.zh-CN.md](GENERICS.zh-CN.md)。

### 3.3 模块与包系统现状

文件 = 模块，默认私有，`pub` 显式导出；`import M` / `import M as x` 绑定模块
别名，`from M import name as local` 绑定名字；`pub` 检查覆盖函数、struct、enum、
trait 与 variant，`pub` 字段/方法逐个标注。模块装载器在 driver 包里：多文件
程序的后序装载、`name$<file>` 改名、循环 import 拒绝、重复顶层名拒绝、`main`
只在根文件，均已是当前语义（见 [MODULE_SEMANTICS.zh-CN.md](MODULE_SEMANTICS.zh-CN.md)）。

编译器自身不再拼接：`compiler/vela.pkg` 是 **9 个包**的 workspace（core、lexer、
syntax、sema、interp、llvm_shim、llvm_sys、llvm_backend、driver），依赖是包清单
里显式的路径依赖，`compiler/vela.lock` 记录包图；`vela-pkg.exe` 在构建时写出
`--pkg-context`，编译器按包上下文解析 `from core import ...`、
`from sema.checker import ...` 这类包限定 import，并拒绝包级 import 环。模块
加载仍然是**整程序**的：所有被 import 的模块在同一次编译里合并、改名；没有
按包独立目标文件或增量编译。`std.*` 仍由 `library/std/src/<module>/mod.vel`
提供（`VELA_STD` 或 workspace `stdlib/` 覆盖层优先），编译器源码不依赖 std。
LLVM-C 桥是叶子包 `llvm_sys`（`llvm_sys.vel` 129 个私有 LLVM-C `unsafe extern
c def` + 129 个 typed `pub unsafe def llvm_c_*`；`vela_mem.vel` 7 个 `vela_*`
原始内存 helper）与 `llvm_shim`（92 个 `unsafe def vshim_*`、`abi_bridge.vel`
唯一 int ↔ typed 转换层；`llvm_c.vel` 已删除）；driver 另有 1 个私有 `_exit`
extern；非 `pub` raw extern 在多文件程序中按模块私有（`name$<file>`，后端恢复
C 符号）。std 的 47 个 OS/C extern 已由 task-37 收口到
`library/std/src/sys/windows.vel` 与 `std.sys` 门面，业务模块 0 extern；
safety-api 后 `std.mem` 裸地址入口/`std.bytes` 裸访问为 `unsafe def`、`Buffer`
move-only、`Channel` 为不透明 typed handle（codec/free/unlock/wait/join/
shutdown 为 `unsafe def`）。剩余 FFI 债是 `llvm_shim` 内部 int 句柄表/状态块、
`abi_bridge.vel`、7 个 `vela_mem_*` int 地址、`size_t` 等 x64 int、无所有权/
生命周期句柄类型、`std.sys` 47 个 extern 的 x64 int 指针 ABI（I-06/I-07 完整
项未完成；见
[FFI_SYS_BOUNDARY.zh-CN.md](FFI_SYS_BOUNDARY.zh-CN.md)）。包/模块边界的完整论证、
迁移阶段与当前验证（570/0、1,010 captures、fixpoint 54,736,467、1,281 tracked）
见 [COMPILER_ARCHITECTURE.zh-CN.md](COMPILER_ARCHITECTURE.zh-CN.md)。

## 4. 自举与标记

`compiler/bootstrap/vela-seed.exe.gz` 是已检入的原生编译器二进制种子：本仓库自己的 LLVM 后端口从 Vela 编译器源码生成的 Vela 编译器可执行文件（生成或使用它都不涉及 C 代码生成器或生成的 C 编译器）。它以 gzip 压缩形式入库（**1,767,303 字节**，SHA-256 `DE0CFCD8...`；解压 `build/vela.exe` **4,976,128 字节**，SHA-256 `D2DDA0D3...`；0 C 运行时导出、无 runtime object），只负责让全新 checkout 启动；`build/vela.exe` 每次构建都由源码重新产生。它是仓库唯一预编译产物、唯一可接受的 stage0；sha256、来源与可复现的重生成步骤见 [compiler/bootstrap/README.md](../compiler/bootstrap/README.md)。

构建逻辑是 Vela（`tools/build.vel`，编译为 `build/build.exe`）。`tools/build.ps1` 只是 stage0 启动器：从种子恢复 `build/vela.exe`，再用它编译 `tools/build.vel`。驱动的顺序：

1. 解压原生引导种子到 `build/vela.exe`（没有 C 编译器引导步骤）；
2. 用 seed 构建 `tools/vela-pkg.vel` 得到 `build/vela-pkg.exe`；
3. `vela check compiler --target-dir build/cpkg --locked`：经 `vela-pkg` 校验
   workspace 的全部 lib/bin 目标（每个目标带 `--pkg-context`），并写出
   `build/cpkg/.vela-pkg-context.txt`；副本放到
   `build/compiler-pkg-context.txt` 供测试使用；
4. 用 seed 通过包上下文编译 `compiler/pkgs/driver/src/main.vel`，把产物
   `main.exe` 移入 `build/compiler.exe`（第二代编译器）；
5. 两代编译器各自对 `compiler/pkgs/driver/src/main.vel`（同一个
   `--pkg-context`）执行 `emit-llvm`，逐字节比较 IR；
6. 把第二代复制为 `build/vela.exe`；加 `-RegenerateSeed` 时把第二代重新压缩写回 `compiler/bootstrap/vela-seed.exe.gz`（刷新入库种子资产的唯一方式）；
7. 包构建路径冒烟：晋升后的编译器经 `vela-pkg build compiler --target-dir
   build/pkgbuild --locked`（`--out`，不落 `.ll`）重新构建整个 workspace；
   `driver` bin 必须产出，`lexer` bin 复制到 `build/vela-lexer.exe`。

`LLVM-C.dll` 放在 `build/vela.exe` 旁边。仓库里没有 C 源：编译器的 typed LLVM-C 绑定是 `compiler/pkgs/llvm_sys` 包，`compiler/pkgs/llvm_shim` 是 Vela 适配层（`abi_bridge.vel` 为内部 int 句柄 ↔ typed 句柄的唯一转换层；`llvm_c.vel` 已删除）。构建不调用任何 C 编译器，也不链接 C shim 对象或 runtime object；链接器显式加 `libcmt.lib`，加载的程序文本里出现 `LLVMContextCreate`（即携带 llvm_shim）时才加 `LLVM-C.lib`。`build` 不再二次调用自身 `emit-llvm` 写临时 `.ll`。链接批处理自行从已安装的 MSVC 工具集与 Windows SDK 目录填入 `LIB`，`lld-link` 以 `/brepro` 链接（PE 时间戳取输入哈希而非时钟），因此同源同编译器产出逐字节相同的可执行文件，这也是 `-RegenerateSeed` 可复现的原因。gzip 编解码是 `tools/seed.ps1`（Vela 语言没有压缩原语）；`-Quiet`、`-Tests`、`-TestOnly`、`-Fast`、`-Filter`、`-UpdateDigests`、`-Report` 都是驱动的开关；`-Dev` 是单代开发快路径（seed 解压 → 构建包工具 → check 编译器 workspace → 一次自编译 → 晋升 `build/vela.exe`，跳过 stage2 IR/fixpoint/seed 重打包/包构建冒烟；size 档实测 163s → 88s，O2 时 82s、97s 与热机 56s 为历史；**不是验收门禁**）；`VELA_NO_OPT=1` 配 `-Dev`/`-TestOnly` 跳过 O2（仅 dev；输出未优化，不能用于验收；未优化编译器解析大型源会栈溢出，测试验收必须用正常 O2 编译器）；`VELA_SIZE_OPT=oz|os|off` 选择工具链优化档（默认 `oz`：`default<O2>` 加每函数 `optsize`/`minsize`、除 `main` 外 internal linkage、`globaldce`、两遍 `iroutliner`；用户 `vela build/run` 输出与 `-Dev` 自编译仍为 O2；fixpoint 比较两代默认 O2 IR）。**size 档未达减半**：compiler 8,412,672→4,976,128 字节（−40.85%）、seed 2,719,827→1,767,303 字节（−35.03%）；稳态完整构建约 428s（过渡约 498s；原 O2 约 276s）；`-Dev` 88s。`-Shards N` 并行测试（6 shards 全量 570/0 冷约 136–181s；path hash 分片、fixpoint 独占最后 shard、每 shard 独立 capture/summary/`.done`；`-UpdateDigests`/`-Filter` 仍串行）；**仅 Vela 的内容哈希构建/测试缓存**（`f777fa3` 合入 `tools/build.vel`，`build/cache`，64 位 FNV 双哈希内容键含 `VELA_NO_OPT`/`VELA_STD`/`VELA_SELF`/生效的 `VELA_SIZE_OPT` 档；失败不缓存；`-Filter`/`-UpdateDigests` 永远真跑；`VELA_NO_CACHE=1` 绕过）热实测：`build\build.exe -Quiet` **0.78–1.1s**、热全量测试 **1.0s**、经未改 PowerShell stage0 `tools\build.ps1 -Quiet` 热全量 **3.3s**（**未达 100×/2.5s**，瓶颈=inflate seed 0.46s + 用 seed 重编译 `build.vel` 约 1.5–2s + 缓存命中约 0.8–1.1s + PS 启动/复制 DLL；此前 `92714b4` 的 0.548–0.611s/0.76s/1.10s 与 2.79–4.13s 约 80–95× 为历史）。**脚本源码已减半**（`88165cd`/`6590f11`：四项合计 5,636 行/203,676 B → 2,717 行/99,734 B，保留 48.2% 行/49.0% 字节；**不是代码量减半**：纯代码行 4,744→2,698 −43.1%，注释 572→19、空行 320→0、2 空格缩进；size 档 `vela-pkg.exe` 由 418,816 进一步降到 345,600 B）；**小工具减半仍受静态 CRT 地板限制**；二进制体积未达减半。编译器把对象 scratch 写到 `build/tmp`（测试时 `tests/.work/tmp`）：每个步骤的批处理把 `TEMP`/`TMP` 指过去，不依赖系统 TEMP 的残留或写权限。

## 5. 测试

- `tests/manifest.txt` 是唯一样本清单。模式：`run`（LLVM 编译并执行，且解释器输出一致）、`native`（只编译执行，用于宿主 FFI）、`interpret`、`refuse`、`refuse-interp`、`panic`、`ok`、`dumps`（lexer+parser digest）、`lex`、`parse`、`fixpoint`。
- `tests/run_tests.vel` 是测试运行器；除非 `VELA_SELF` 指定别的编译器，它测试 `build/vela.exe`。测试驱动（`build\build.exe -TestOnly`，`tests/run.ps1` 调用它）负责准备 `tests/.work/`、构建运行器并转发参数；`tests/run.ps1` 只保证驱动存在。清单中 `compiler/pkgs/**` 的 `ok`/`parse`/`fixpoint` 用例会由运行器自动追加 `--pkg-context build/compiler-pkg-context.txt`（由构建写出）；`lex` 仍是单文件语义。`fixpoint` 自编译出的编译器会被复制到 `build/` 再运行（`LLVM-C.dll` 在那），因此 `compiler/pkgs/driver/src/main.exe` 不会脱离 `build/` 运行。`-Shards N`（`tests/run_tests.vel <shard> <count>`）把用例按 path hash 分片（fixpoint 独占最后 shard、每 shard 独立 capture/summary/`.done`，`tools/build.vel` 生成 batch、后台启动、等待、聚合日志）；`-UpdateDigests`/`-Filter` 仍串行。当前全量 **570/0（1,010 captures）**；测试驱动默认复用内容哈希测试缓存（`VELA_NO_CACHE=1` 绕过，失败不缓存，`-Filter`/`-UpdateDigests` 永远真跑）。
- `tests/cases/probes` 是测试输入；原来的 C 后端研究脚本与独立 safety 探针已删除。
- `tests/golden/digests.txt` 只锁定 lexer/parser 输出；由 `tests/run.ps1 -UpdateDigests` 以只跑 digest 的模式显式更新，不会写入 `.out/.err` 期望。

## 6. 工具边界

长期维护的工具：Vela 写的 `tools/build.vel`、`tools/check-repository.vel`、`tools/vela-pkg.vel`，以及薄的 PowerShell stage0/编解码包装 `tools/build.ps1`、`tools/seed.ps1`、`tools/check-repository.ps1`、`tests/run.ps1`；可选助手 `tools/fetch-llvm.ps1`（LLVM 下载）。`tools/link-compiler.vel` 已删除，`build/compiler.vel` 不再生成。编辑器插件、GUI/IDE 演示、一次性探针、历史计划文档与第二套后端已移出本树。仓库卫生检查由 `tools/check-repository.vel`（`tools/check-repository.ps1` 启动）完成，检查被跟踪/未跟踪的大文件、明显不应入库的文件、`compiler/pkgs` 布局、模块行数棘轮（默认 2,000 行；`lower_expr.vel`/`interp_exec.vel` 2,300、`parse_grammar.vel`/`generics.vel` 2,200、`resolver.vel` 2,100 有显式且不可增长的额度，见 COMPILER_ARCHITECTURE）以及 llvm-abi 的 ABI 门禁（`llvm_sys` 以外除 driver 单个 `_exit` 不得有 raw extern、raw 声明必须私有、`llvm_sys.vel` 恰 129 个 LLVM-C 且无 `vela_*`、`vela_mem.vel` 恰 7 个 `vela_*`、`ptr_from_int`/`ptr_to_int` 仅在 `abi_bridge.vel`、`llvm_backend` 不得依赖/导入 `llvm_sys`）。`llvm_backend`、`checker`、`interpreter`、`parser`、`llvm_shim` 均已在包内拆为多模块；`llvm_sys/src/llvm_sys.vel` 是唯一 LLVM-C extern 文件，`vela_mem.vel` 放 7 个 `vela_*` 原始内存 helper，driver 的 `_exit` 是另一个非 LLVM extern。

## 7. 下一版要动的边界

当前编译器仍有 0.1 原型留下的心智负担：`+` 重载字符串、`f"..."` 在词法阶段改写、`print` 变参内建函数、`async/await` 与 `errdefer` 等特殊语法。这些问题不在目录层解决，而属于 [REDESIGN.zh-CN.md](REDESIGN.zh-CN.md) 的语言层范围。`parallel for` 与 `pure` 已从词法器、解析器、检查器、运行时和后端中整套移除，bootstrap seed 也已重生成。

当前 P2 状态（详见 ROADMAP 第 0 节与 FEATURE_GAP_MATRIX）：task-36 仍 in_progress；task-25 仍 in_progress（safe-refs 第一、第二切片 `c79dbc7`/`de21926` 已合入但远未完整：已有返回引用+单输入生命周期省略、`&*r`/`&mut *r` 重借用、`*r += v`、通过引用调方法，11 run + 42 refuse；typed raw pointers 已全 pointee 但无 provenance/边界/UB 检测；仍缺 NLL/显式生命周期参数、多输入引用消歧、引用字段/聚合/闭包/全局、方法返回引用、Drop/部分移动、切片视图等）；task-38 未完成（`Channel` 已 typed、裸访问/codec 为 `unsafe def`，但无 RAII/Drop/guard、`Mutex<T>`+poisoning、Send/Sync、泛型通道、typed thread spawn、M:N）；task-39 第一切片已落、其余开放；task-40 语言设计基线已完成（`7a21b21`）但宏/cfg/const eval/`import *`/re-export/`pub(crate)`/完整 trait/切片等未实现；task-19 进行中（`-Dev`/`VELA_NO_OPT`/`-Shards N`、内容哈希构建/测试缓存 `f777fa3`、size 档 `01d8e3f`、脚本源码减半 `88165cd`/`6590f11` 已合入；热实测（`team/scripts-core` 分支）`build.exe -Quiet` 0.78–1.1s、热全量测试 1.0s，经 PowerShell stage0 `tools\build.ps1 -Quiet` 热全量 3.3s 未达 100×/2.5s，size 档二进制未达减半且冷构建约 428s，脚本源码已减半但非代码量减半（纯代码行 4,744→2,698 −43.1%）；100× rustc 未测未达）；task-15 backlog。硬指标均未达成/未认证。
