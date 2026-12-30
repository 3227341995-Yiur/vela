# Vela 包、工作区与标准库布局（第一切片）

本文记录 **当前分支已经实现并有测试覆盖** 的包/工作区架构，不把目标写成现状。
实现分两层：

状态基线：main `6590f11`（2026-12-30）。编译器是 `compiler/vela.pkg` 的
**9 包** workspace（core、lexer、syntax、sema、interp、llvm_shim、**llvm_sys**、
llvm_backend、driver；40 个库模块 / 42 个 `.vel` 含 2 个 bin、真实 import/pub、
无拼接；`llvm_sys` 为 llvm-abi 新增的 typed LLVM-C 叶子包，当前 129 个 LLVM-C
extern/typed 包装）；fixpoint
**54,736,467 bytes**、全量 **570 passed / 0 failed（570 checks，1,010 captures）**、
checkrepo ok、**1,281 tracked files**；seed 1,767,303 字节/解压 4,976,128 字节
（size 档，**二进制未达减半**；vela-pkg.exe 345,600 B）；仅 Vela 的内容哈希
构建/测试缓存 `f777fa3` 已合入（热实测（`team/scripts-core` 分支）
`build\build.exe -Quiet` 0.78–1.1s、热全量测试 1.0s；经未改 PowerShell stage0
`tools\build.ps1 -Quiet` 热全量 3.3s，未达 100×/2.5s）；size 档 `01d8e3f` 已合入
但二进制未达减半；**脚本源码已减半**（`88165cd`/`6590f11`：四项 5,636 行/203,676 B
→ 2,717 行/99,734 B，48.2% 行/49.0% 字节；非代码量减半：纯代码行 4,744→2,698
−43.1%，注释 572→19、空行 320→0、2 空格缩进）。标准库与工具链仍需包化，根仓库仍无
`vela.pkg`；Vela 保留自有包管理器/清单/锁格式（`vela-pkg`、`vela.pkg`、
`vela.lock`、`[dependency.<name>]`、`packages/`；禁止 vela.toml/Cargo.toml/
`[dependencies]`/`crates`）。

- `tools/vela-pkg.vel` 编译成 `build/vela-pkg.exe`，负责 `vela.pkg`、工作区、
  路径依赖图、`vela.lock`、目录约定、`new`、目标发现以及逐目标调用编译器。
- 编译器只在 `compiler/pkgs/driver/src/pkgctx.vel` 中消费一个显式的包上下文文件
  （`--pkg-context`）并解析 `import <package>` / `import std.<module>`；它不读
  `vela.pkg`，不解析工作区，也不理解锁文件。

`build/vela.exe` 仍是唯一对用户展示的 CLI：`build`、`run`、`check`、`test`、
`lock`、`manifest`、`new` 在包模式下把参数原样委托给同目录的 `vela-pkg.exe`；
以 `.vel` 结尾的 `lex/count/parse/nodes/check/run/debug/build/emit-llvm` 单文件
命令保持原来的路径与语义（`check`/`build`/`parse`/`emit-llvm` 接受
`--pkg-context`（任何加载模块的模式都需要它），`build` 接受 `--out`，
`check` 接受 `--lib-root`，供包工具使用）。

## 1. 借鉴、改造与自创

| 来源 | 借来的成熟做法 | Vela 的改造 / 不照搬之处 |
|---|---|---|
| Rust / Cargo（目录布局、manifest、workspace、lock、new） | 项目/包目录约定：`src/main.vel` 或 `src/lib.vel`（库）、`tests/`、`examples/`、`benches/`、`.gitignore`；仓库基准目录名 `benches/`；并借鉴一个清单描述包；`[package]` 元数据；`[lib]`/bin 目标；显式路径依赖；工作区成员共享一份 lock 和输出目录；`--locked` 拒绝隐式改写锁文件；`vela new` 生成项目 | 只对齐目录结构，不照搬 Cargo 配置：清单仍是 Vela 自己的严格行式 `vela.pkg`（不是 TOML，节名保留 `[dependency.<name>]`），锁仍是 `vela.lock`，工具体系仍是 `vela-pkg`；v1 只支持**虚拟工作区**（根清单只有 `[workspace]`，不能同时是包）；版本要求是精确 `MAJOR.MINOR.PATCH`，没有 semver 区间/registry/checksum；没有 profile、feature、build script。目标自动发现只扫描 `tests/*.vel`、`examples/*.vel`、`benches/*.vel` 的直接文件，不递归。工作区成员目录由根清单 `members` 显式列出，不强制 Cargo 的 `crates/`；夹具沿用 `packages/`。 |
| Go modules / workspaces | `go mod` 的直白可读性；工作区把多个本地模块放进同一构建；import 可见性由显式依赖决定；单一依赖图、确定性排序；用显式构建配置（类似 `importcfg` / `-modfile`）把解析结果交给编译器，而不是把模块语义塞进编译器 | 不做模块路径/域名式包名；包名必须是 Vela 标识符 `[a-z][a-z0-9_]*`。没有 `replace/exclude/retract`、最小版本选择（MVS）、`go.sum`、代理/校验数据库。v1 依赖只有显式相对路径，且要求依赖包有 `[lib]`；所有依赖索引直接写进上下文文件，编译器无需知道锁与工作区。 |
| Python `src/` 布局、标准库可发现性 | 把可导入源码与 `tests/`、`examples/` 分开；显式 `src/` 布局避免“当前目录碰巧可导入”；标准库有单一命名根并可被环境变量覆盖；项目本地扩展放在显式路径中，按确定优先级查找 | 不以 `sys.path` 式的多路径回退来猜包：裸模块名先看导入者同目录，再查显式解析出的包命名空间；`std.*` 先 `VELA_STD`，再工作区 `stdlib/` 覆盖层，最后工具链 `library/std/src`，没有 `site-packages`、隐式当前目录或 `.pth`。`stdlib/` 是工程级覆盖层，不进入依赖图，也不能被单个依赖注入；它和 `docs/`、`tools/` 一样是可选用户约定，不由 `vela new` 默认生成。 |
| 本项目原有模块/布局规则 | 文件=模块、默认私有+`pub`、`import`/`from`、`std.` 显式命名空间、`library/std/src/<module>/mod.vel`、顶层 `examples/`、`tests/manifest.txt` 语料清单 | 保留这些语义并与包规则合成：包内 `src/` 仍按文件拆模块；`library/std/src` 路径和 `tests/manifest.txt` 不动，避免破坏自举链与并行分支；新增的包管理器是独立 Vela 程序，编译器前端只增加上下文装载和很少的解析钩子。 |

参考资料（官方文档，仅作为设计对照）：

- Cargo manifest / workspaces / lock / new：
  [manifest](https://doc.rust-lang.org/cargo/reference/manifest.html)、
  [workspaces](https://doc.rust-lang.org/cargo/reference/workspaces.html)、
  [Cargo.lock](https://doc.rust-lang.org/cargo/guide/cargo-toml-vs-cargo-lock.html)、
  [cargo new](https://doc.rust-lang.org/cargo/commands/cargo-new.html)
- Go modules / workspaces：
  [Go Modules Reference](https://go.dev/ref/mod)
- Python 布局与导入：
  [src layout vs flat layout](https://packaging.python.org/en/latest/discussions/src-layout-vs-flat-layout/)、
  [src layout specification](https://packaging.python.org/en/latest/specifications/src-layout/)、
  [PEP 420 namespace packages](https://peps.python.org/pep-0420/)、
  [sys.path initialization](https://docs.python.org/3/library/sys_path_init.html)

## 2. 清单格式 `vela.pkg`

清单是 UTF-8（允许 UTF-8 BOM）、LF 或 CRLF 换行的行式文本；注释只允许整行
（首个非空白字符 `#`）；字符串是双引号 ASCII 可打印文本，支持 `\\`、`\"`、
`\n`、`\t` 转义；不允许行内注释、非 ASCII 字符串或多行字符串。未知的节/键、
重复的节/键/目标名/包名都是错误（`vela: package error: ...` 到 stderr，退出码 2），
不会静默忽略。

```text
format = 1

[package]
name = "hello"
version = "0.1.0"
edition = "2026"

[lib]
path = "src/lib.vel"

[bin.hello]
path = "src/main.vel"

[dependency.util]
path = "../util"
version = "0.1.0"       # 可选；存在时必须精确匹配依赖包版本
```

规则：

- 第一项（在第一个节之前）必须是 `format = 1`，且只能出现一次；节顺序自由，
  解析结果与排序无关。
- `[package]`：`name`、`version`、`edition` 全部必填。
  - `name`：`[a-z][a-z0-9_]*`，1..64 字符；不能是 Vela 关键字/上下文保留字
    （`def`…`lambda`、`pub`、`trait`、`impl`、`async`、`await`、`self`、
    `Self`、`unsafe`、`from`、`as`）或保留命名空间 `std`。
  - `version`：严格 `MAJOR.MINOR.PATCH`，每段 1..9 位数字、无前导零；v1 没有
    prerelease/build 元数据。
  - `edition`：当前只接受 `"2026"`。
- 目标：至少声明一个 `[lib]` 或 `[bin.<name>]`；`[lib]` 最多一个。
  - 目标路径必须是相对、`/` 分隔、无 `.`/`..` 段的 `.vel` 文件，且位于 `src/`
    下；拒绝绝对路径、盘符、反斜杠与其它段字符（只允许 ASCII 字母数字
    `_ . -`）。这使“源码在 `src/`”是语法规则而不是约定。
  - `[bin.<name>]` 的 `name` 为 `[a-z0-9][a-z0-9_-]*`；run 类目标（bin/test/
    example）在一个包内共享唯一的名字空间；`[lib]` 的目标名等于包名，允许与
    同名 bin 共存（`vela build` 自动先校验库再构建 bin）。
- 依赖：`[dependency.<name>]`，`<name>` 必须满足包名规则；`path` 必填，是相对
  清单目录的 `/` 路径，允许 `.`/`..` 并在解析时规范化；`version` 可选且为精确
  版本。一个包最多 32 个直接依赖，重复依赖名是错误。
- 工作区：根清单可有 `[workspace] members = ["packages/app", ...]`；成员路径是
  相对根目录、无 `.`/`..` 的 `/` 路径，不能重复；最多 64 个成员。`[workspace]`
  只能出现在根清单，且 v1 不允许与 `[package]` 同文件（虚拟工作区）。
- 数组只用于 `members`（必须单行、无尾逗号）；没有 inline table、多行字符串、
  数字/布尔/浮点值等其它类型。

`vela manifest <路径>` 是只读检查与规范化视图：按包名字节序打印解析出的包图、
依赖和按 kind（lib→bin→test→example）再按名字排序的目标；它不写锁、不编译。

## 3. 项目目录布局

新建包（`vela new <dir> [--lib]`）按 Rust/Cargo 的标准目录约定确定性生成：
默认是单 bin 包（只有 `src/main.vel`），`--lib` 是单 lib 包（只有
`src/lib.vel`）；不再默认生成自创的 `docs/`、`stdlib/`、`tools/` 目录。

```text
<path>/
  vela.pkg            清单（默认只有 [bin.<name>]；--lib 只有 [lib]）
  src/main.vel        bin 根（默认）；包内模块也放在 src/ 下
  src/lib.vel         库根（--lib）；`import <name>` 加载它
  tests/smoke.vel     集成测试：tests/<target>.vel，每个文件是独立测试程序
  examples/demo.vel   示例：examples/<target>.vel，每个文件是独立示例程序
  benches/bench.vel   基准：benches/<target>.vel，每个文件是独立基准程序
  .gitignore          忽略 /build/ 与二进制/IR 输出
```

约定：

- `src/`：包源码。`import <pkg>` 加载声明的 `[lib]` 路径；`import <pkg>.<a>.<b>`
  依次尝试 `<root>/src/a/b.vel` 与 `<root>/src/a/b/mod.vel`。只有声明了 `[lib]`
  的包才可被当作包命名空间导入（只靠 bin 的包不能被测试复用内部代码）。
- `tests/*.vel`、`examples/*.vel`、`benches/*.vel`：只扫描直接子文件，名字须匹配
  `[a-z0-9][a-z0-9_-]*.vel`；按文件名字节序发现，与文件系统枚举顺序无关；目标
  名是去掉 `.vel` 的文件名，路径记录为 `tests/<name>.vel` /
  `examples/<name>.vel` / `benches/<name>.vel`。只有工作区成员（以及独立根包）
  会贡献发现目标；仅作为路径依赖被加载的包只贡献其 `[lib]`。
- `benches/` 的目标 kind 是 `bench`：出现在 `vela manifest` 的包图中，`vela check`
  会校验全部 bench，`vela build --target <bench>` 构建其可执行文件；`vela test`
  不运行 bench，`vela run --target <bench>` 也不接受它。目前没有 `vela bench`
  命令（见 §9）；bench 程序可以 `vela build --target <bench>` 构建后直接运行
  `<target-dir>/<package>/<bench>.exe`。
- `docs/`、`tools/`、`stdlib/` 是可选用户约定，不被包规则隐式编译，也不由
  `vela new` 默认生成：`docs/` 放文档，`tools/` 放项目工具源码，`stdlib/` 是
  下面的标准库覆盖层。
- `build/` 是默认输出根（`--target-dir` 可改）；包产物位于
  `<target-dir>/<package>/<target>.exe`，上下文文件与临时捕获也在该目录，全部
  可由构建重新生成，不入库。编译器自己就是一个包工作区：
  `compiler/vela.pkg`（虚拟工作区，**9 个成员** `core`/`lexer`/`syntax`/`sema`/
  `interp`/`llvm_shim`/`llvm_sys`/`llvm_backend`/`driver`）+ `compiler/vela.lock`；
  每个成员有 `vela.pkg` 和 `src/`。`library/std/src`、`tests/`、`examples/`、
  `benches/`、`docs/`、`tools/` 仍在仓库顶层未搬动；std 尚未成为带清单的包。
  旧的 `tools/link-compiler.vel` 拼接工具已删除，`build/compiler.vel` 不再生成。
  架构与迁移阶段见 [COMPILER_ARCHITECTURE.zh-CN.md](COMPILER_ARCHITECTURE.zh-CN.md)。

## 4. 工作区、依赖解析与模块解析

解析入口是命令给出的路径：目录则找其 `vela.pkg`，或直接给 `*.pkg` 文件；省略
路径时为当前目录的 `vela.pkg`。解析结果（全部相对调用时工作目录、确定性排序）：

1. 读根清单。若为包，它是一个独立根包（`path = "."`）；若为虚拟工作区，先
   加载全部成员清单，成员按清单顺序加载但输出/选择按包名排序。
2. 包名在整张图中必须唯一；同名的两个不同路径是错误。工作区中重复包名同样
   报错。
3. 逐个包解析直接依赖：
   - 依赖目录的规范化工作区相对路径 = `normalize(当前包路径 + "/" + path)`（当前
     包为根时基址是 `"."`）。允许 `..` 退出工作区，规范化后仍以 `/` 记录。
   - 若图中已有同名包：其规范化路径必须相同，否则“already resolved at …”错误；
     有 `version` 要求时必须精确相等。
   - 否则加载该目录的 `vela.pkg`（必须是包，不能是工作区）；其 `name` 必须等于
     依赖表键名；版本要求精确匹配；必须有 `[lib]`（否则“has no [lib] target”）。
   - 依赖图最多 128 个包；每个包直接依赖最多 32 个；每条边都经显式路径和清单
     解析，不访问网络。
4. 依赖图做显式栈 DFS 环检测，错误打印完整环 `a -> b -> a`。
5. 仅工作区成员/独立根包自动发现 `tests/`、`examples/`、`benches/`；重复的
   非 lib 目标名在发现时即报错。
6. 模块解析（编译器侧，`compiler/pkgs/driver/src/pkgctx.vel`）按以下顺序：
   - `std.*`：标准库规则，见 §6；
   - 裸模块名先按原规则在**导入者同目录**找 `name.vel` / `name/mod.vel`；
   - 再按包命名空间：根段必须是上下文中的包名，且该包对导入者所属包可见。
     **包归属**由导入文件路径与各包根目录的最长前缀匹配确定；只有“自己”或
     “直接声明并已解析的依赖”可见；间接依赖（传递依赖）和未声明的同工作区
     包都不可见。`import util.extra` 与 `import util` 受同一可见性规则约束。
   - `import <pkg>` 加载该包清单声明的 `[lib]` 路径；`import <pkg>.<rest>` 在
     `<pkg>/src/<rest>` 下找 `.vel` 或 `/mod.vel`。
   - 查找顺序固定为“相对模块先于包命名空间”；如果 `src/` 里同时有同名本地
     模块，它优先于包导入（与现有语言“同目录先查”一致）。这是有意的确定性
     规则而非回退猜测。
   - 报错区分：未知包走原“no module named … beside …”诊断；已知但未声明的包
     报 `package 'x' is not a declared dependency of package 'y'`；依赖无 `[lib]`
     报专门诊断；缺失子模块列出查找过的两个路径。

包命令行把解析结果写成 `<target-dir>/.vela-pkg-context.txt`：首行
`vela-pkg-context<TAB>1`，`wsroot<TAB><fs root>`，随后每包一行
`pkg<TAB>name<TAB>root<TAB>wsrel<TAB>libpath<TAB>flags<TAB>depIdxCsv`，字段以 TAB
分隔、路径为调用时工作目录下的文件系统拼写。编译器把它加载进 `mem` 的保留区
（`1400000..1431296`，`PKG_MEM`/`PKG_MEM_END`），只保存加载器需要的字段；上下文
缺失或格式错误直接拒绝编译。包工具每次调用编译器前重写此文件。

## 5. 锁文件与可复现策略

`vela.lock` 位于工作区根（独立包即包根），由 `vela lock` 生成；`build`、`run`、
`test`、`check` 在解析后**同步**锁文件（缺失或不一致则写回，除非 `--locked`），
`lock --check` 和所有 `--locked` 命令只验证不改写。

格式是严格规范化的行式文本（LF）：

```text
# vela.lock - generated by `vela lock`; do not edit.
format = 1

[package.util]
version = "0.1.0"
edition = "2026"
path = "../util"
dependencies = []
```

包节按包名字节序排列；`path` 是相对锁文件所在目录（工作区根/独立包根）的
规范化 `/` 路径；`dependencies` 是直接依赖名按字节序排列的数组。锁内容只由
清单与路径图决定，无时间戳、无绝对路径、无环境变量、无 host 路径；同一输入
在不同机器/目录调用下生成完全相同的字节。`--locked` 在锁缺失或与重算结果
不同时以退出码 2 拒绝，且不写任何文件；`lock` 成功打印写入的路径与包数，
`lock --check` 成功打印 `lock <path> is up to date`。

**v1 可复现性边界（诚实说明）**：只解析显式本地路径依赖，因此可复现性的来源是
“清单 + 锁 + 这些路径下的源码”。锁没有对路径依赖源码做内容哈希/校验和（改源码
不必改锁，类似本地 path 依赖；也不同于 Go 的 `go.sum`）；没有 registry、
版本索引、semver 区间求解、离线 vendor 缓存、校验数据库、签名或发布流程。
锁文件不做向后兼容保证，格式版本由 `format = 1` 标识。后续加 registry 时必须
为内容寻址与版本求解重新设计锁，而不是把当前字段硬扩成“像 Cargo.lock”。

## 6. 标准库命名空间与目录约定

- 标准库模块只在 `<std-root>/<module>/mod.vel`（`<module>` 可继续用 `/` 嵌套），
  由 `import std.<module>` 访问；`std` 是保留包名，包清单/依赖表不能使用。
  `library/std/src/` 顶层仍禁止扁平 `.vel` 文件（`tools/check-repository.ps1`
  已强制）。当前模块表见 `library/std/src/`（bytes、collections、encoding、fmt、
  fs、io、iter、math、mem、net、path、str、sync、sys、test、text、thread、time）；
  `sys` 是 OS/PAL 边界（`sys/windows.vel` 集中 47 个 `unsafe extern c def`，
  `sys/mod.vel` 是安全 typed 门面）。
- 标准库根查找优先级：
  1. 环境变量 `VELA_STD`（显式覆盖）；
  2. 处于包/工作区模式时，`<workspace-root>/stdlib/`（独立根包的 workspace root
     是包根；工作区是工作区根），即本项目的本地标准库覆盖层；它**先于**工具链
     标准库，且按 `stdlib/<module>/mod.vel` 同样规则解析；
  3. 从根源文件目录向上最多 16 层找到的 `library/std/src/`（现有工具链回退；
     Vela 仓库自己的 stdlib 仍在这个位置）。
- 覆盖层示例：测试夹具 `tests/fixtures/pkg/hello/stdlib/locale/mod.vel` 让该包
  和其依赖导入 `std.locale`；工作区夹具 `tests/fixtures/pkg/ws/stdlib/tag/mod.vel`
  对所有成员与外部依赖生效。覆盖层是工作区级、显式路径的，单个依赖包不能
  注入另一个工作区的 `std`。它可以同名声明的工具链模块被本地文件遮蔽；这是
  本地覆盖层的明确语义（类似 `PYTHONPATH`/`-I` 的优先级），不是安全边界；
  工具链 stdlib 自身仍以 `library/std/src` 为准。
- 版本化/签名/完整性/命名空间隔离的 stdlib 包（例如把 std 作为普通包加
  manifest）尚未实现；v1 只规定目录、命名和查找顺序。

## 7. 命令行

`build/vela.exe` 保持旧单文件命令；以下命令交给 `vela-pkg.exe`：

```text
vela new <dir> [--lib]
vela manifest [<dir|vela.pkg>]
vela lock [<dir|vela.pkg>] [--check]
vela check [<dir|vela.pkg>] [--package <name>] [--target <name>] [--target-dir <dir>] [--locked]
vela build [<dir|vela.pkg>] [--package <name>] [--target <name>] [--target-dir <dir>] [--locked]
vela run [<dir|vela.pkg>] [--package <name>] [--target <name>] [--target-dir <dir>] [--locked] [-- <program args...>]
vela test [<dir|vela.pkg>] [--package <name>] [--target <name>] [--filter <substring>] [--target-dir <dir>] [--locked]
```

- 参数可放在位置路径前后；`--` 只有在 `run` 中有意义。没有位置路径时默认
  当前目录；位置参数以 `.vel` 结尾的 `build/run/check` 走旧单文件编译器命令
  （不走包工具）。包命令中再出现 `.vel` 路径会得到明确错误。
- 选择规则：
  - 无 `--package`：独立包选根包；工作区选全部成员（按包名排序）。`--package`
    必须指向成员，否则报 `not a workspace member` / `unknown package`。
  - `check`：默认检查所选包的全部目标（lib/bin/test/example/bench），并校验闭包中
    仅作为依赖出现的包的 `[lib]`；`--target` 精确选择（同一包内 lib 与 bin 同名时
    两者都被选中）。
  - `build`：默认校验所选包与依赖的 lib，并构建所选包的 bin；`--target <bin、
    example 或 bench>` 构建该目标（要求唯一，跨包同名时报 ambiguous）。库目标
    没有独立归档产物，仅做前端/类型检查（`--lib-root` 跳过入口检查）。示例用
    `--target <example>` 构建或 `run --target <example>` 运行；bench 用
    `--target <bench>` 构建后直接运行产物。
  - `run`：无 `--target` 时在所选包中找一个唯一 bin；`--target` 可指定唯一
    bin 或 example（不接受 bench，见 §3）。它**构建并运行本地可执行文件**（与
    raw `vela run file.vel` 的解释执行不同）；程序参数从 `--` 之后原样转发。
    程序退出码通过 `_exit` 传播；只在成功时打印 `built <exe> …` 后接程序自身输出。
  - `test`：构建并运行所选包 `tests/` 下发现（或 `--target` 指定）的测试程序；
    每个测试的 stdout/stderr 被捕获，成功打印 `test <pkg>::<target> ... ok`，
    失败打印 `FAILED (exit N)`、分隔的捕获输出与原因；最后打印
    `test result: ok. N passed; 0 failed` 或 `FAILED...`，有失败时退出码 1。
    `--filter` 对 `pkg::target` 做子串过滤；`--target` 精确匹配测试目标名。
  - `lock`：写锁并打印 `locked <path> (<N> packages)`；`--check` 只比较并打印
    `lock <path> is up to date` 或拒绝。
  - `manifest`：验证并打印规范化包图/目标表，只读。
- 编译器内部（包工具使用）新增：`check <file> --pkg-context <file> [--lib-root]`、
  `build <file> --pkg-context <file> --out <exe>`；`build` 时跳过 `.ll` 文本落盘，
  因此包目标不依赖 `self emit-llvm` 子进程；"是否链接 `LLVM-C.lib`"按加载程序
  文本判断（`LLVMContextCreate`），所以携带 `llvm_shim` 的程序（编译器自身）也
  能经包构建产出（`vela-pkg build compiler --out` 已作为构建冒烟）。
- 所有 `--` 选项均有严格校验：未知选项、重复的 `--package/--target/
  --target-dir/--filter`、对命令无效的选项、多余位置参数都会失败并给确定诊断。

## 8. 测试与证据

- `tests/fixtures/pkg/hello`：独立包，lib + bin + tests/smoke + examples/demo,
  examples/args + 本地 `stdlib/locale` 覆盖层 + 路径依赖 `../util`（其下还有
  `src/extra.vel` 子模块）；提交 `vela.lock`。
- `tests/fixtures/pkg/ws`：虚拟工作区（app、core 两成员，app 依赖 core 与工作区
  外 `../util`），共享 `vela.lock`、工作区 `stdlib/tag` 覆盖层、成员 tests/
  examples。
- `tests/fixtures/pkg/bad/*`：负例（未知键、非法名字/版本/edition、缺 format、
  未闭合字符串、目标越出 `src/`、无目标、重复 bin、缺失依赖、版本不匹配、依赖
  无 lib、循环依赖、缺失/越界成员、package+workspace 混用、过期/缺失锁、
  未声明工作区依赖的导入）以及 `failtest`（失败测试捕获与退出码）。
- `tests/cases/pkg/pkg_cli.vel`（`tests/manifest.txt` 的 `native pkg_cli`；它驱动
  宿主编译器/链接器并运行生成的原生 exe，按 manifest 规则用 host-only 的
  `native` 模式）是自检语料：从仓库根运行 `build/vela.exe` 的包命令、检查
  stdout/stderr/退出码/文件、运行真实生成的 exe 与测试，并覆盖 `vela new` 的
  Cargo 式目录布局（默认只有 `src/main.vel`、`--lib` 只有 `src/lib.vel`，
  自动生成 `tests/smoke.vel`、`examples/demo.vel`、`benches/bench.vel`，不生成
  `docs/`、`stdlib/`、`tools/`）、bench 目标发现/校验/构建；黄金输出
  `tests/golden/pkg_cli.out` 只含成功摘要（失败时打印具体 `FAIL ...`）。
  解释器路径的包解析尚未接入，见 §9。
- 手工证据命令（在仓库根）：

```powershell
.\build\vela.exe manifest tests\fixtures\pkg\hello
.\build\vela.exe lock tests\fixtures\pkg\ws --check
.\build\vela.exe run tests\fixtures\pkg\hello --locked --target-dir tests\.work\pkg\t_manual
.\build\vela.exe test tests\fixtures\pkg\ws --locked --target-dir tests\.work\pkg\t_manual
```

## 9. 明确缺口与后续方向

- 包命令只走原生编译/运行（`run` 构建后执行）；包上下文尚未接入解释器，
  `vela run <pkg>` 不是解释执行，解释器与编译器的包解析一致性只能通过编译
  路径与单文件旧语义测试间接覆盖。
- 没有 registry、版本区间求解（semver）、`go.sum` 式内容校验、vendor/offline
  缓存、发布/打包或签名；`version` 是精确串比较，`path` 是唯一依赖来源。
- 虚拟工作区不支持根包、排除项、默认成员、成员自身锁文件/嵌套工作区、从成员
  目录向上发现工作区根（命令应在工作区根或以显式路径指向工作区根）。
- vela-pkg 没有 profile/优化等级选项、增量编译缓存、并行目标构建；测试默认串行执行
  （task-19 已加 `build\build.exe -Shards N` 并行分片与 `-Dev`/`VELA_NO_OPT`
  开发开关；`-UpdateDigests`/`-Filter` 仍串行；包目标构建仍串行；构建/测试缓存
  `f777fa3` 位于 `tools/build.vel` 的构建/测试阶段，不是模块级增量编译；
  `VELA_SIZE_OPT` 是工具链 size 档开关，当前 129 个 LLVM-C extern），失败
  输出整段捕获而不做测试框架级断言/过滤注解；库目标没有 rlib/静态库产物；
  单元测试（库内测试）未实现，只有 `tests/*.vel` 集成测试。
- 包构建跳过 `.ll` 落盘（`--out`）；"是否链接 LLVM-C.lib"已改为从加载的程序
  文本判断（`LLVMContextCreate`），所以携带 `llvm_shim` 的程序（编译器自身）
  现在可以经包构建产出（`vela build compiler` 已作为构建冒烟）；raw build 也
  不再二次调用自身 `emit-llvm` 写临时 `.ll`。包目标仍用 Windows `cmd` 的目录
  枚举/重定向/引号，跨平台工具链尚未迁移。
- 目标名/包名限制为小写 ASCII；清单字符串限制为可打印 ASCII；路径没有做
  Windows 设备名保留、重解析点/符号链接规范化或大小写不敏感冲突检测。
- `stdlib/` 覆盖层可遮蔽工具链模块且无签名/版本/完整性约束；工具链标准库仍
  以 `library/std/src/` 和现有 `VELA_STD` 为根，尚未把标准库本身迁移成一个
  带清单的普通包，也没有 `std` 包的 lock/版本记录。
- 目录约定只对齐 Rust 的 `benches/` 与项目脚手架（`src/`、`tests/`、`examples/`、
  `benches/`）；清单/锁/CLI 仍是 Vela 自己的 `vela.pkg`/`vela.lock`/`vela-pkg`，
  工作区成员目录仍由 `members` 显式给出（夹具用 `packages/`），不强制 `crates/`。
  没有 `vela bench` 命令：bench 只做发现、`vela check` 校验和
  `vela build --target <bench>` 构建，不由 `vela test`/`vela run` 执行。
- Vela 仓库的编译器部分已是 `compiler/vela.pkg` 工作区（**9 个包**：core、lexer、
  syntax、sema、interp、llvm_shim、llvm_sys、llvm_backend、driver；`vela.lock`、
  每个包 `src/`、真实 import/pub、无拼接），测试用的包上下文由构建写到
  `build/compiler-pkg-context.txt`；`run`/`debug` 尚未接 `--pkg-context`。
  stdlib 仍是工具链根（`library/std/src`，未成为带清单的包）；`tests/manifest.txt`
  仍是语料清单；`tools/` 尚未包化。std 的 47 个 `unsafe extern c` 已由 task-37
  （合并 `765ebc9`）收口到 `library/std/src/sys/windows.vel` 与 `std.sys`
  （`sys/mod.vel`）门面，业务模块 0 extern；safety-api（`7ea5821`）后 `std.mem`
  裸地址入口/`std.bytes` 裸访问为 `unsafe def`、`Channel` 为不透明 typed handle
  （codec/free/unlock/wait/join/shutdown 为 `unsafe def`），但 `std.sys` 仍是
  std 模块而非独立 `vela.pkg` 包；把整个仓库迁移到包图（std、工具链、增量/并行
  构建）是后续阶段，见 COMPILER_ARCHITECTURE §3.4，未在本切片中伪装完成。
