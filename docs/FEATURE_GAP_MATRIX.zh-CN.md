# Vela 特性缺口矩阵（持续更新）

## 状态基线（main `6590f11`，2026-12-30）

`2d84e00`（2026-12-29）的历史基线保留：`765ebc9` 合并 task-37（stdlib 47 个
OS/UCRT/Winsock extern 收口到 `std.sys`/`sys/windows.vel`）；`592cf6a` 合并
task-36 Phase 1/2/3a（8 包 workspace、真实 import/pub、link-compiler 删除）；
`2d84e00` 并入 Phase 3b 与检查器类型一致性修复。**task-36 整体仍 in_progress**，
剩余大模块、SCC 簇、可见性与内部 int 桥未完成；严格边界见
[SELFHOST_CLOSURE.zh-CN.md](SELFHOST_CLOSURE.zh-CN.md)。

`c79dbc7` 之后合入（截至 `6590f11`）：

- **llvm-abi**（`eba68d9`）：新增独立叶子包 `compiler/pkgs/llvm_sys`——12 个
  opaque 句柄空 struct + **129 个私有 LLVM-C `unsafe extern c def`**（llvm-abi
  时为 125，size 档为 `iroutliner` 新增 `LLVMGetFirstFunction`/
  `LLVMGetNextFunction`/`LLVMCountBasicBlocks`/`LLVMGetValueName2` 后为 129；
  按 LLVM 23.1.1 头文件逐项核对；旧 130/123 计数有误）+ 129 个 typed
  `pub unsafe def llvm_c_*` 包装；7 个 `vela_*` 原始内存 helper 放
  `llvm_sys/src/vela_mem.vel`（`vela_mem_*`，仍 int 地址）。
  `llvm_shim/src/llvm_c.vel` 删除；`abi_bridge.vel` 是 shim 内部 int 句柄/状态块
  ↔ typed 句柄的唯一转换层（`ptr_from_int`/`ptr_to_int` 仅此文件；`sh_llvm_c_*`
  129 个一调用转发）；`llvm_shim.vel` + `shim_helpers.vel` 是 92 个
  `unsafe def vshim_*`（87 个 `pub`）；`llvm_backend` 不直接依赖 `llvm_sys`；
  driver 单个私有 `_exit` raw extern；语言级补齐多文件 extern 私有作用域/符号
  恢复/C 原型命名。**剩余 FFI 债**：`llvm_shim` 内部 handle 表/状态块仍是 int、
  `abi_bridge.vel`、7 个 `vela_mem_*` int 地址、`size_t` 等仍 x64 int、无所有权/
  生命周期句柄类型、无 32 位/非 Windows（I-06/I-07 完整项未完成）。
- **ptr-model**（`c4d0c86`）：typed raw pointers 补齐全 pointee（bool/f32/struct/
  array/嵌套/函数/泛型等）、`addr_of` place、alloc/realloc/memcpy/alignment/cast、
  泛型交互；仍无 provenance/边界/UB 检测，不能当作安全引用。
- **task-40 语言设计基线**（`7a21b21`）：`docs/LANGUAGE_DESIGN_BASELINE.zh-CN.md`
  ——11 域 241 条机制、P0 42/P1 140/P2 59、19 个提案；宏/注解/cfg/const eval/
  `import *`/re-export/分组导入/`pub(crate)`/模块接口/prelude/完整 trait/切片等
  仍是结构性空白（有基线不等于已实现）。
- **task-39 第一切片**（`2581dd1`）：encoding/str/path 线性化（base64/hex/
  percent/utf16/utf32、replace/upper/lower/repeat/pad_left、path.normalize）；
  8 KiB encoding 峰值 **651.2 MB/385ms → 2.68 MB/17ms**；新 100 KiB **42ms/8.5MB**；
  旧 base64 100 KiB 理论 8.89GB。仍开放 runtime `ll_concat_into` malloc 不释放/
  arena 回收、std 其他 O(n log n) 复制、分配统计/上限/OOM、compiler 内部拼接热点。
- **safety-api 第一切片**（`7ea5821`）：`std.mem` 的 `block/release/load_i64/
  store_i64/load_byte/store_byte/copy/fill` 改 `unsafe def`；`std.sys` 对应 8 个
  `mem_*` unsafe；`std.bytes` 裸访问 `text_at/store_text/load_u8/store_u8/
  append_bytes` unsafe，`Buffer` 加私有 token 变 move-only；`std.sync.Channel`
  为不透明 typed handle（私有 int raw、无安全构造/codec、invalid 安全返回错误）；
  `channel_to_word/from_word`、mutex/condvar codec、`channel_free/mutex_free/
  condvar_free`、`mutex_unlock`、`condvar_wait`、`thread.join`、`net.shutdown`
  等改 `unsafe def`；`mutex_lock`/wake/`spawn`/`close_socket` 仍安全。unsafe
  内部仍无运行期边界/悬垂/double-free/数据竞争检查；RAII/Drop/guard、`Mutex<T>`+
  poisoning、Send/Sync、泛型 Sender/Receiver、typed thread spawn、M:N 全部仍是
  **task-38 未完成**。
- **safe-refs 第一切片**（`c79dbc7`）：`&T`/`&mut T`、`&place`/`&mut place`、
  `*r` 读、`*r = v`/`(*r).f = v`/`(*r)[i] = v` 写；函数参数可引用；保守词法
  借用检查（共享可并存、可变独占、借用期间防写/移动/再借用；共享/可变冲突、
  非 mut 取 `&mut`、通过 `&T` 写、从引用移出、返回引用、引用字段/数组/临时借用/
  闭包捕获/调用实参别名冲突等拒绝）；`&T` Copy、`&mut T` move-only；解释器
  `interp_ref.vel` + LLVM 双路径一致；5 个 run + 24 个 refuse 测试（`ref_*`）。
- **safe-refs 第二切片**（`de21926`，`fedf774`，task-25 phase 2）：返回引用
  （函数恰好一个引用参数时的单输入生命周期省略）、`&*r`/`&mut *r` 重借用、
  `*r += v` 复合赋值、通过引用调方法（自动解引用）；`sema/check_ref.vel` 等
  落地；引用测试变为 **11 run + 42 refuse**；全量 **570 checks（1,010
  captures）**，解释器/LLVM 双路径一致。**仍缺**：NLL/最后使用分析、显式
  生命周期参数（`'a`）、多输入引用消歧、引用字段/struct/enum/数组/闭包/全局
  聚合、方法返回引用、引用与 raw pointer/FFI 转换、Send/Sync/async 引用、
  Drop/部分移动、provenance/边界/UB 检测、数组/`str`/`bytes` 切片视图（只有
  `str` 的 `s[a:b]`/`s[a:]`）；借用是根绑定粒度（`&mut s.a` 与 `&s.b` 冲突）。
  安全引用仍保守，**不可宣称比 Rust 安全**；**task-25 仍 in_progress/未完成**。
- **task-19 进展**：`-Dev` 单代开发快路径（size 档实测 163s → 88s；O2 时 82s、
  97s 与热机 56s 为历史）、环境 `VELA_NO_OPT=1` 配 `-Dev`/`-TestOnly` 跳过 O2
  （仅 dev，输出未优化不能验收；未优化编译器解析大型源会栈溢出，测试验收必须用
  正常 O2 编译器）、`-Shards N` 并行测试（`tests/run_tests.vel <shard> <count>`，
  path hash 分片、fixpoint 独占最后 shard、每 shard 独立 capture/summary/`.done`；
  `tools/build.vel` 生成 batch、后台启动、等待、聚合日志；`-UpdateDigests`/
  `-Filter` 仍串行）；**6 shards 全量 570/0 冷实测约 136–181s**（旧 546 时
  136–163s、串行约 496s/500s 为历史）。**仅 Vela 的内容哈希构建/测试缓存已
  合入**（`f777fa3`，`tools/build.vel`，`build/cache`，64 位 FNV 双哈希内容键含
  `VELA_NO_OPT`/`VELA_STD`/`VELA_SELF`/生效的 `VELA_SIZE_OPT` 档；失败不缓存；
  `-Filter`/`-UpdateDigests` 永远真跑；`VELA_NO_CACHE=1` 绕过）：热实测
  （`team/scripts-core` 分支，脚本重构后）`build\build.exe -Quiet`
  **0.78–1.1s**、热全量测试 **1.0s**；经未改 PowerShell stage0
  `tools\build.ps1 -Quiet` 热全量 **3.3s**（**未达 100×/2.5s**，瓶颈=inflate
  seed 0.46s + 用 seed 重编译 `build.vel` 约 1.5–2s + 缓存命中约 0.8–1.1s + PS
  启动/复制 DLL；此前 `92714b4` 的 0.548–0.611s/0.76s/1.10s 与 2.79–4.13s 约
  80–95× 为历史）。**脚本源码已减半**（`88165cd`/`6590f11`：四项合计 5,636 行/
  203,676 B → 2,717 行/99,734 B，保留 48.2% 行/49.0% 字节；**不是代码量减半**：
  纯代码行 4,744→2,698 −43.1%，注释 572→19、空行 320→0、2 空格缩进；小工具减半
  受静态 CRT 地板限制）；增量模块/前端缓存、并行 lowering/构建未做；100× rustc
  未测未达。
- **size 档**（`01d8e3f` 合入 `team/size`，`74d2b61`/`37a996e`；`92714b4` 把
  生效的 `VELA_SIZE_OPT` 档计入构建/测试缓存键）：`VELA_SIZE_OPT=oz|os|off`，
  默认 `oz`——`default<O2>` + 每函数 `optsize`/`minsize` + 除 `main` 外 internal
  linkage + `globaldce` + 两遍 `iroutliner`；用户程序 `vela build/run` 仍默认
  O2，`-Dev` 自编译保持 O2，fixpoint 比较两代默认 O2 IR。**未达减半**：
  compiler.exe/vela.exe 8,412,672→**4,976,128 B（−40.85%，59.15%）**；seed gz
  2,719,827→**1,767,303 B（−35.03%，64.97%）**；build.exe 217,600→195,584
  （−10.1%）；vela-pkg.exe 586,752→**345,600 B**（−41.1%；脚本减半使 size 档
  产物由 418,816 进一步降到 345,600，其余工具二进制不变）；check-repository.exe
  180,224→172,544（−4.3%）；run_tests.exe 209,408→191,488（−8.6%）；
  vela-lexer.exe 270,848 未变（不在清单）。size 档全量 **570/0（1,010
  captures）**、fixpoint **54,736,467 字节一致**、seed 稳态重生成可复现、
  checkrepo ok（1,281 tracked）。代价：完整稳态构建约 **428s**（过渡约 498s；
  原 O2 约 276s；自编译 size 档 262–311s vs O2 63–86s，主要花在两遍
  `iroutliner`）；`-Dev` 88s。
- **脚本源码减半**（`88165cd` 合并 `team/scripts-core`、`6590f11` 合并
  `team/scripts-pkg`）：`tools/build.vel` 1,628 行/59,524 B → 815 行/30,072 B、
  `tests/run_tests.vel` 994/36,359 B → 406/15,167 B、`tools/check-repository.vel`
  524/18,127 B → 254/10,488 B、`tools/vela-pkg.vel` 2,490/89,666 B → 1,242/
  44,007 B；四项合计 5,636 行/203,676 B → **2,717 行/99,734 B（48.2% 行/49.0%
  字节）**。**不是代码量减半**：纯代码行 4,744→2,698（−43.1%），注释 572→19、
  空行 320→0、2 空格缩进（偏离 4 空格 Vela 风格，已知 tradeoff）。功能/CLI/输出/
  退出码不变；验证：fixpoint 54,736,467、570/0（1,010 captures）、checkrepo ok
  1,281 tracked、`vela-pkg` 新旧 exe 对 `tests/fixtures/pkg` 60/60 例逐字节一致
  （`pkg_cli` 70 项断言）、`build.vel` 多过滤集输出一致、`-Dev`/`VELA_SIZE_OPT=off`
  缓存键 miss/hit 正确、批处理临时文件落在 `build\_*.bat`；自指 golden 仅更新
  `tests/golden/digests.txt` 的 `lex run_tests`/`parse run_tests`
  （263654113→332663025、176696448→170784957），其余 60 条摘要不变。

`6590f11` 实测基线（除脚本源码、缓存性能与 `vela-pkg.exe` 外沿用 `92714b4` 实测）：

- **C/C++ 跟踪源 0**；`runtime/` 已删除；C 运行时导出 **0**；ignored 0；seed 唯一
  预编译资产。
- LLVM-C 桥：`compiler/pkgs/llvm_sys`（12 opaque 句柄空 struct + 129 个私有
  LLVM-C `unsafe extern c def` + 129 个 typed `pub unsafe def llvm_c_*`；
  `vela_mem.vel` 7 个 `vela_*` helper）与 `compiler/pkgs/llvm_shim`（92 个
  `unsafe def vshim_*`、87 个 `pub`；`abi_bridge.vel` 唯一 int ↔ typed 转换层，
  `sh_llvm_c_*` 129 个一调用转发）；driver `_exit` 1 个私有 extern；
  `llvm_backend` 不依赖 `llvm_sys`；`link-compiler.vel` 与 `build/compiler.vel`
  已删除。
- 编译器 `compiler/vela.pkg` workspace：**9 包、40 个库模块**（42 个 `.vel` 含
  2 个 bin；约 45.5k 行）——core、lexer、syntax、sema、interp、llvm_shim、
  llvm_sys、llvm_backend、driver；真实 file=module、默认私有 + 显式 `pub`、
  `from ... import ...`，包级 DAG 无环；`compiler/vela.lock` 已提交（9 包）；
  导入/pub 仍是“标识符出现”生成的过宽集合；非 `pub` `unsafe extern c def` 在
  多文件程序中按模块私有（`name$<file>`，后端擦除后缀）；`VM`/`Ctx`/`LG` 字段
  全 `pub`、无 `pub(package)`——不是成熟可见性设计。
- 构建/测试/检查逻辑在 Vela：`tools/build.vel` **815 行/30,072 B**（原 1,628 行/
  59,524 B；含内容哈希构建/测试缓存）、`tools/check-repository.vel` 254 行/
  10,488 B（原 524/18,127 B；含模块行数棘轮）、`tests/run_tests.vel` 406 行/
  15,167 B（原 994/36,359 B）、`tools/vela-pkg.vel` 1,242 行/44,007 B（原
  2,490/89,666 B）；合计 **2,717 行/99,734 B**（原 5,636 行/203,676 B；保留
  48.2% 行/49.0% 字节）。**脚本源码已减半**（`88165cd`/`6590f11` 已合入；**不是
  代码量减半**：纯代码行 4,744→2,698 −43.1%，注释 572→19、空行 320→0、2 空格
  缩进；小工具减半受静态 CRT 地板限制）；**未达减半**的 size 档数据见上。
  最大模块 `interp_exec.vel` 2,300 行（其余 >2,000：`lower_expr` 2,296、
  `generics` 2,167、`parse_grammar` 2,109、`resolver` 2,058）。
- PowerShell 只剩 stage0/编解码/薄包装：`tools/build.ps1` 58 行、`tools/seed.ps1`
  38 行（gzip）、`tests/run.ps1` 26 行、`tools/check-repository.ps1` 42 行；
  `tools/fetch-llvm.ps1` 193 行可选。**构建/链接路径无 `cl.exe`/`vcvars`**；
  MSVC/UCRT 库目录（`libcmt.lib` 等）仍是链接输入；`benches/run_bench.vel` 仍自带
  `find_vcvars`（不在构建路径）。
- 标准库的 **47 个 `unsafe extern c def`**（net 18、mem 15、sync 9、thread 3、fs 2）
  全部在 `library/std/src/sys/windows.vel`，业务模块 0 extern；`std.sys`
  （`sys/mod.vel`）是 typed PAL 门面，但仍是 std 模块而非带 `vela.pkg` 的独立包，
  平台仍只有 Windows，能力仍是词法 `unsafe` + 人工契约（见
  `docs/FFI_SYS_BOUNDARY.zh-CN.md`）。safety-api 后 `std.mem` 裸地址入口与
  `std.bytes` 裸访问是 `unsafe def`、`Buffer` 为 move-only、`Channel` 为不透明
  typed handle、codec/free/unlock/wait/join/shutdown 为 `unsafe def`；unsafe 内部
  仍无运行期边界/悬垂/double-free/数据竞争检查。
- 构建 IR fixpoint **54,736,467 bytes identical**（比较两代默认 O2 IR；历史：
  `c79dbc7` 54,242,435，llvm-abi 52,067,667，2d84e00 51,378,068）；完整测试
  **570 passed / 0 failed**（570 checks，1,010 captures，含 `selfhost_fixpoint`；
  引用用例 11 run + 42 refuse），真实全量两次 570/0；`checkrepo` ok（**1,281
  tracked files**；`compiler/pkgs` 布局 + 行数棘轮）；seed
  `compiler/bootstrap/vela-seed.exe.gz` **1,767,303 字节**，SHA-256
  `DE0CFCD8C6CCA5795E78EEC64481C617B48C74407267211E2D5F3FD21D217D4D`；解压
  `build/vela.exe` **4,976,128 字节**，SHA-256
  `D2DDA0D37EBD3BACDAA2E45DDFD20D692F87B934FE41CDEC17DB76A2627E57E5`；由已验证
  stage2 经 canonical codec 重打包，inflate/repack 往返哈希一致、稳态重生成
  可复现；仍是预编译 stage0。历史：`c79dbc7` seed 2,693,851 字节/解压 8,334,848
  字节；size 前 seed 2,719,827 字节/解压 8,412,672 字节。
- 布局：Rust 风格已完成（task-34，合并 `db1ea07`）——仓库顶层 `benches/`（原
  `benchmarks/` 改名）、`compiler/`、`library/std/src/`、`examples/`、`tests/`、
  `tools/`、`docs/`；`vela new` 脚手架 `src/`、`tests/`、`examples/`、`benches/`；
  **保留 Vela 自有包管理器**（`vela-pkg`、`vela.pkg`、`vela.lock`、
  `[dependency.<name>]`），workspace fixture 仍用 `packages/`；不是克隆其他语言的
  包格式。
- `benches/` 只有 Vela 基准源与 `benches/results/` 历史结果；C++ 对照源与旧
  benchmark `.ps1` 此前已删除。
- 硬指标仍未达成/未认证：易用对齐 Python、安全比 Rust 更强、运行时比 C++ 更快、
  构建比 rustc 快 100×、高并发低延迟低内存；完全自举的严格边界（LLVM-C/OS ABI、
  预编译 seed stage0、PowerShell stage0/gzip、MSVC/UCRT 库）仍存在，不得写成全部
  清除。
- 下一步（按序）：task-36 剩余（大模块/SCC、共享状态、可见性、内部 int 桥、
  std/tools 包化与根 workspace）→ task-25 完整内存/安全引用模型（第一、第二切片
  已合入 `c79dbc7`/`de21926`，仍远未完整）→ task-38 `std.sync`/`std.thread`
  重做 → task-39 剩余（runtime `ll_concat_into` malloc/arena、其他线性化、
  分配统计/上限/OOM、compiler 内部拼接热点）→ task-19 剩余（小工具静态 CRT 地板、
  冷构建耗时、增量模块/前端缓存与并行 lowering；100× rustc 未测未达；内容哈希
  构建/测试缓存 `f777fa3`、size 档 `01d8e3f` 与脚本源码减半 `88165cd`/`6590f11`
  已合入，但 size 档未达减半、脚本源码减半不是代码量减半）→ task-15 内建/诊断/
  语法 backlog。task-40 已完成（`7a21b21`）。

## 历史演进记录（保留；截至 `12f0a00`；`6d0c60b` 收口结果见上方状态基线）

历史沿革（保留；记录截至 `12f0a00`；`6d0c60b` 的最终合并事实以上方“状态基线”为准）：此前 main 已合入 selfhost raw-memory 与 typed-pointer helpers 迁移、
host/startup args/env/now 迁移、file/process IO 迁移（`vl$read_text` 等 5 个）、
FFI unsafe 边界、async cancel/TaskGroup、examples 现代化、typed raw pointers、
pkg manifest/workspace/lock、BSS 默认 arena 性能、owned String/TextBuilder/
growable List/Map/缓冲文件 IO 与 runtime 句柄表；并合并 team/shos 的 OS 并发适配器、team/selfhost 的 file/process IO、team/shrt 的 arena/runtime_init 与 team/shrt-rest 的 rt 句柄表迁移：OS 并发
适配器（thread/lock/condvar/cpu_count）12 raw 导出、5 个 IO 导出、2 个 arena 导出与 3 个 rt 导出改由 LLVM 生成
`vl$os_*`/`vl$read_text` 等/`vl$runtime_init`/`vl$arena_alloc`/`vl$rt_*` internal helper（沿用各自 UCRT/Win32 边界），四族在合并树共存。
team/shasync 再把 async/Promise 执行器前端的 8 个 raw C 导出迁为 LLVM 生成 `vl$...`
internal helper（`ll_emit_async_helpers`），共享状态改为生成模块的 6 个 `vl$async_*`
globals（`ll_async_globals`），并与 team/shrt2 的 176128 容量布局对齐。
team/shasync2（2026-12-26）再把最后 4 个 raw async/Promise 导出
（`vela_promise_fulfill`、`vela_future_await`、`vela_block_on`、`vela_task_ctl`）连同
等待/完成半边、observer/job runner `_setjmp` frame、取消级联与 TaskGroup 记账迁入
LLVM 生成 `vl$...` internal helper，6 个 `vl$async_*` globals 改为模块私有；C 运行时
导出面 **0 个 `vela_llvm_*` + 0 个 raw `vela_*` = 0 个导出**。
2026-12-28 进一步物理删除 `runtime/vela_runtime.h`（原 37 行）与
`runtime/vela_llvm_runtime.c`（原 46 行纯注释空占位）：`vela_str` 两字段布局移入
`runtime/vela_llvm_shim.h`，`vela_str_lit` 移入 shim 的 static inline；链接器不再接收
runtime object，Windows 显式带 `libcmt.lib`；build 只编译 LLVM-C shim（3925 行，唯一
剩余 C 源）；C++ benchmark 源 `matmul.cpp`/`sieve.cpp` 及旧 benchmark `.ps1` 也已删除。
`_setjmp`/`longjmp` 是仅剩 UCRT ABI：`_setjmp` 声明 `returns_twice`，x64 下它是
`__intrinsic_setjmp`，隐藏第二参数是调用者 RSP（生成码用 `llvm.stacksave.p0` 传入）；
新增 shim 原语 `vshim_type_array` 与 `vshim_fn_set_returns_twice`。构建 fixpoint
**49,987,412 bytes identical**（seed 2,510,943 字节）；完整测试
**460 passed / 0 failed**（460 checks，868 captures，含 `selfhost_fixpoint`）。
链接源码 169,084 nodes / 312,602 tokens（NODE_MAX 176,128 余 7,044、token 393,216
余 80,614；无需再抬容量）。`tools/build.ps1` 与 `tests/run.ps1` 现把编译器临时
scratch 放到仓内 `build/tmp` / `tests/.work/tmp` 并显式创建，修掉系统 `%TEMP%`
被清理后构建失败（以及原生对象写入系统 TEMP 被拒）的问题。原生 seed 仍为预编译
二进制，PowerShell/LLVM/MSVC 工具链与 LLVM-C shim C 边界仍在；**C 运行时语义/
导出已清零，但不是零 C 文件、最小 seed 或完整内存模型**。
本表按 Python 语言参考/PEP（async/await、数据模型、迭代/生成器、
模式匹配、typing 与错误传播）、Rust Reference/async book（泛型、traits、
所有权/借用、Future）、Go/C 标准等权威规范的语义要求审计当前代码；
**不是功能已完成声明**。

状态：`集成验证` 已合并并跑过完整套件；`进行中` 有独立 worktree/owner；
`部分` 只完成切片；`未分配` 无人负责，是下一轮必须补齐的大项。

| 领域 | 必须达到的能力 | 当前状态与证据 | owner/task | 明确缺口 / 下一步 |
|---|---|---|---|---|
| 模块系统 | 文件=模块、默认私有、显式 pub、import/from、类型/函数/成员/枚举可见性 | 集成验证，`aa10683`；模块过滤与完整套件覆盖可见性正负例 | — | 模块级重新导出/签名文件；逻辑模块身份不再依赖内部 `$file` 链接名 |
| 并发同步原语 | 真实 mutex/condvar/有界多生产多消费通道、正确唤醒/关闭 | 集成验证，`3001a3b` + `ccfe2d1`；原生线程/通道测试 | task-6 completed | 无静态 Send/Sync、句柄可复制、消息只有 64 位 word、无超时/取消/select/poisoning；Windows-only |
| stdlib 字节/编码/文本/IO | 可增长缓冲、严格 UTF-8/BOM、公开/私有 API 收口；无上限 split/join、文本切片、泛型 Display、类型化 Reader/Writer；**task-21** move-only `token` + runtime 句柄表 → owned 可增长 `String`/`TextBuilder`、Codec 约束泛型 `List`/`Map`、缓冲 `FileReader`/`FileWriter` 与缺失/空区分文件 Result | 集成验证：`08c212c` + `7146379`（字节/编码）；`9416b3e`/`ff93491`（`text` 严格 UTF-8 标量层、`fmt` 泛型 Display+FormatSpec、`io` Reader/Writer/Result；`str.split/lines` 惰性、`join` 无固定槽）；task-21（stdlib-dev，已验证，详见 `OWNED_TEXT_COLLECTIONS_FILEIO.zh-CN.md`）：`owned_text`、`io_file`、`collections_grow`、`runtime_handle_growth` 编译+解释逐字节一致，3 个拒绝例 | task-7 + task-14 completed；task-21 stdlib-dev slice completed | 无自动 Drop（显式 `finish`/`release`/`close`，之后再用由 runtime 拒绝）；`Map` 线性扫描无哈希/remove，非 Copy 元素不支持；无 f-string `Display`、内存 Writer、文件元数据、异步 IO、grapheme/规范化；`Buffer` 仍仅编译路径；解释器长循环后状态问题（见文档）；generic struct method 返回类型在赋值上下文有 checker 缺口 |
| runtime 自托管 | 语言语义/runtime 从 C 迁到 Vela/LLVM 生成码，C 只剩最小 LLVM-C/OS ABI | 已完成（`6d0c60b`）：C 运行时语义/导出 0，`runtime/` 删除，LLVM-C 桥迁入 Vela；FFI/OS 边界仍是 task-36 债。以下为 `12f0a00` 前后的迁移历史（当时仍有 LLVM-C shim C、工具链与预编译 seed，非完整自举；12f0a00 已删 runtime C 文件、链接不再带 runtime object）：`b1bd3e6`/`6697b62`/`037aa10` 删除 intern；`cfbc4ed` 删整/布尔输出；`d24e6aa`/`4b02f09` 再删 stdout/stderr/float 输出 6 个导出，`vela_llvm_*` 18→12；task-17 切片（2026-12-26）删除 1,932,946 字节/29,851 行生成 C 编译器 `compiler/bootstrap/vela.c` 与 old-emitter→C 引导依赖，改为 LLVM 构建的原生编译器种子 `vela-seed.exe.gz` 解压引导；selfhost `f758522` 把 7 个 raw memory 导出（alloc/release/load_i64/store_i64/load_u8/store_u8/copy）改为 LLVM 后端每模块生成的 `vl$mem_*` internal helper（只调 UCRT malloc/free/memmove），raw `vela_*` 33→26，`runtime/vela_runtime.h` 删死 legacy static helper 净 -287 行（1556→1269），`runtime/vela_llvm_runtime.c` 764→718 行；FFI `e009a2f`/`531502e` 合入 main `4a968b7` 并重生成 seed 2,249,855 字节；task-18 在该 base 上把 Promise 执行器 C 导出 13→11（cancel/TaskGroup 5 导出合并为 `vela_task_ctl(op,a,b,c)`，Error 访问器 kind/line/message 移入 LLVM 读固定四字布局），raw 26→24，`vela_llvm_runtime.c` 1057 行；合并 FFI 后重建原生 seed 2,341,257 字节，build fixpoint 45,379,506 identical；team/selfhost 增量（合并 ccd86b8）把 typed raw-pointer 的 9 个 `vela_ptr_*` C 导出迁为 LLVM 生成 `vl$ptr_alloc_*`/`vl$ptr_null`/`vl$ptr_sum_i64` internal helper（只调 UCRT malloc），实测 raw 33→24，`vela_llvm_runtime.c` 1101→1063 行，seed 2,390,761 字节，fixpoint 46,397,213 identical；team/selfhost 再增量（合并 5667c3a / task-21 rt 表与 BSS arena）：host/startup 5 个 `vela_llvm_*` 导出（set_args/argc/arg/env/now）迁为 LLVM 生成的 `vl$argc`/`vl$arg`/`vl$env`/`vl$now` + 入口直接写 `vela.host.argc`/`argv` globals（外部仅 UCRT getenv/strlen 与 kernel32 GetSystemTimePreciseAsFileTime），实测 `vela_llvm_*` 15→10，raw 仍 24，导出 39→34，`vela_llvm_runtime.c` 1533→1514 行，seed 2,412,252 字节，fixpoint 46,880,841 identical；team/selfhost 增量（合并 1a9e590 / file-process IO）：5 个 `vela_llvm_*` 导出（read_text/write_text/run_command/file_remove/file_rename）迁为 LLVM 生成 `vl$read_text`/`vl$write_text`/`vl$run_command`/`vl$file_remove`/`vl$file_rename`（外部仅 UCRT stdio fopen/fread/fwrite/fclose/fseek/ftell/fflush/system 与 Win32 RemoveDirectoryA/DeleteFileA/MoveFileExA），`vela_llvm_*` 10→5、raw 仍 24、总导出 34→29；清掉 header 死 host/file 静态 helper（vela_now/set_args/argc/arg/env/read_text/write_text/run_command/file_remove/file_rename/list_dir/cstr 与 Win32 原型块），`vela_runtime.h` 1294→1037 行，`vela_llvm_runtime.c` 1514→1475 行；因新增后端代码触顶 token 262,144 与语法节点 139,264，采用 parked 容量布局（token 池 393,216、tk 2,359,296、tkf/flt 393,216、NODE_MAX 147,456、nd 1,474,560、lit/sty 148,480、MEM_LIBROOT 1,580,000），seed 2,419,323 字节，fixpoint 47,066,017 identical；team/shos 合并 main 587aafd 后 task-27 再删 OS 并发适配器 12 个 raw 导出（thread_spawn/join、lock 4、cond 5、cpu_count）→ LLVM 生成 `vl$os_*` internal helper（Win32 SRWLOCK/CONDITION_VARIABLE/CreateThread/WaitForSingleObject/CloseHandle/GetSystemInfo 直接调用；锁改为非递归 SRWLOCK，其余失败/成功值与旧 wrapper 相同），raw 24→12、`vela_llvm_*` 仍 5、总导出 29→17，`vela_llvm_runtime.c` 1475→1450 行，合并树 fixpoint 47,227,645 identical，seed 2,426,056 字节；team/shrt 增量（同 parked 布局，合并 main 56204a9）：arena_alloc/runtime_init 2 个 `vela_llvm_*` 导出迁为 LLVM 生成 `vl$runtime_init`/`vl$arena_alloc` + 私有 `vela.arena.bss`（256 MB BSS zeroinit）/`vela.arena.state` globals（外部仅 UCRT getenv/atol/memset + kernel32 VirtualAlloc；BSS 默认 256 MB、VELA_ARENA_MB、1 MB 步进 commit、三类 panic exit 2 语义不变），并保留 main 的 OS/IO 生成 helper；三族同树（LG/ll_zero 144 字段，`ll_emit_os_helpers` → `ll_emit_io_helpers` → `ll_emit_arena_helpers`），`vela_llvm_*` 5→3（rt_new/rt_int/rt_text）、raw 12 不变、总导出 17→15，`vela_llvm_runtime.c` 1450→1415 行（50,806 字节）、`vela_runtime.h` 1037→956 行（39,074 字节），`compiler/src/llvm_backend.vel` 11029 行，seed 2,432,750 字节，fixpoint 47,379,073 identical；team/shrt-rest 合并 main 12f24e3（2026-12-26）后删最后 3 个 `vela_llvm_*` 导出（rt_new/rt_int/rt_text）及 8 个 static `vela_rt_*`（map_errno/set_errno/pack/find/alloc_slot/retire/buf_reserve/copy_str）→ LLVM 每模块生成 `vl$rt_*` internal helper（slot 表/空闲表/generation/锁/TLS 错误字用 `vela.rt.*` 私有 globals、SRWLOCK + Win32 TlsAlloc/TlsGetValue/TlsSetValue；外部仅 UCRT malloc/realloc/free/memcpy/memset/memchr、stdio、`_errno`），与 main 的 arena/IO/OS 生成 helper 同树（LG/ll_zero 174 字段；`ll_emit_os_helpers` → `ll_emit_io_helpers` → `ll_emit_arena_helpers` → `ll_emit_rt_helpers`），`vela_llvm_*` 3→0、raw 仍 12、总导出 15→12，`vela_llvm_runtime.c` 1415→959 行（50,806→36,613 字节）、`vela_runtime.h` 956 行（39,074 字节）不变；容量 NODE_MAX 147456→176128（nd 1761280、lit/sty 177152、MEM_NT2 3309568），合并源码 154,481 nodes / 287,223 tokens，seed 2,462,344 字节，fixpoint 48,758,119 identical | task-17 completed/归档；task-32 completed/merged（`6dee340`，LLVM-C shim→Vela）；task-33 completed/merged（`6d0c60b`，工具链与 seed） | 随后 team/shasync（前端 8 导出）与 team/shasync2（等待/完成半边+取消/TaskGroup）把全部 async/Promise helper 迁为 LLVM 生成 `vl$...` internal helper；截至 team/shasync2，**0 个 `vela_llvm_*` + 0 个 raw `vela_*` = 0 个 C 运行时导出**（`vela_llvm_runtime.c` 46 行仅迁移说明、`vela_llvm_shim.c/.h` 3915 行、`vela_runtime.h` 956 行仍为 static helper 与 `vela_str` ABI）；链接源码 169,188 nodes / 312,788 tokens，fixpoint 50,000,877 identical，seed 2,511,160 字节；种子仍是预编译二进制（非最小 seed），PowerShell/LLVM/MSVC 工具链仍在，`vela_runtime.h` 静态 helper 与 shim C 仍在；**不是完整自举**；`12f0a00`（2026-12-28）删除 `runtime/vela_runtime.h`（37 行）与 `runtime/vela_llvm_runtime.c`（46 行注释空占位），链接不再接收 runtime object，`runtime/` 只剩 LLVM-C shim C（`vela_llvm_shim.c` 3162 行 + `.h` 763 行 = 3925 行，102 声明），C++ benchmark 源与旧 benchmark `.ps1` 删除；fixpoint 49,987,412 identical、460/0（868 captures）、checkrepo ok（1011 tracked files）、seed 2,510,943 字节；剩余 shim C、5 个 PowerShell 脚本、MSVC `cl`/`vcvars` 与 LLVM 23.1.1 工具链、预编译 seed，当时仍非零 C、非完整自举（`12f0a00` 状态）；`6d0c60b` 已完成 task-32/33：LLVM-C shim 迁入 `compiler/src/llvm_shim.vel`（3,562 行、131 个 `unsafe extern c def`、x64 int 指针桥），`runtime/` 与 `gen-shim-decls.ps1` 已删，C/C++ 跟踪源 0；C 运行时导出 0；fixpoint 51,019,172、460/0（868 captures）、checkrepo ok（1013 tracked files）、seed 2,551,645 字节；剩余 FFI/OS 边界（131+48 externs、x64 ABI）、PowerShell stage0、MSVC/UCRT 库目录、预编译 seed 为 task-36/P2 债，不是成熟 FFI。 |
| 完全自举与引导工具链 | 仓库无实现 Vela 语义的 C/C++；bootstrap/build/test/check 由 Vela 工具运行；PowerShell 只剩最小 stage0/编解码/薄包装；无 MSVC cl/vcvars；seed 最小可复现；FFI/OS ABI 有清单并继续重设计 | 已完成/合并（P0 收口，`6d0c60b`；数据更新至 `2d84e00`）：C/C++ 跟踪源 0、`runtime/` 删除、C 运行时导出 0；LLVM-C 桥为独立 `llvm_shim` 包（`llvm_shim.vel` 1,793 + `shim_helpers.vel` 1,654 + `llvm_c.vel` 661 行；`llvm_c.vel` 130 个 `unsafe extern c def`（123 LLVM-C + 7 `vela_*`）+ 130 个包装；92 个 Vela `unsafe def vshim_*`（87 `pub`）；driver `_exit` 1 个）、x64 int 指针桥；工具逻辑 Vela（`tools/build.vel` 668、`check-repository.vel` 438、`tests/run_tests.vel` 932）；PowerShell 仅 `build.ps1` 52（stage0）、`seed.ps1` 38（gzip）、`run.ps1` 26、`check-repository.ps1` 37，`fetch-llvm.ps1` 193 可选；无 `cl.exe`/`vcvars`，MSVC/UCRT 库目录仍需；seed 2,564,457 字节；fixpoint 51,378,068、462/0（870 captures）、checkrepo ok（1,056 tracked） | task-32/33/35 completed/merged；task-36 Phase 1/2/3a/3b 已交付/合并（见 COMPILER_ARCHITECTURE）；**task-36 整体仍 in_progress**，Phase 3 剩余与 Phase 4 开放 | 剩余债：task-36 大模块/SCC 簇、共享 VM/表/全局状态、import/pub 词法近似、`VM`/`Ctx`/`LG` 字段全 `pub`、无 `pub(package)`、std/tools 包化与根 workspace、增量/并行编译；FFI/OS 边界（llvm-sys 包已隔离、task-37 把 stdlib 47 extern 收口到 std.sys/windows.vel；x64 int 指针 ABI/typed llvm-sys、完整内存模型、跨平台 PAL 未完成）；PowerShell stage0/编解码、MSVC/UCRT 库目录、预编译 seed stage0、跨平台/LLVM-C ABI；不是成熟 FFI，不得说已清除 |
| 项目/包/工作区目录结构 | Rust 风格目录结构：`compiler/`、`library/std/src/`、包 `src/`、`tests/`、`examples/`、`benches/`；仓库 `benchmarks/`→`benches/`；保留 Vela 自有包管理器（`vela-pkg`、`vela.pkg`、`vela.lock`、`[dependency.<name>]`） | 已完成/合并（task-34，`db1ea07`，最终 `6d0c60b`；task-36 Phase 1–3b 于 `2d84e00` 合入）：仓库 `benches/`（原 `benchmarks/` 改名）、`vela new` 脚手架 `src/`/`tests/`/`examples/`/`benches/`、PACKAGES/README/ARCH 路径已由 layout-dev 同步；保持 Vela 包管理器与清单格式；workspace fixture 仍用 `packages/`（`members` 显式）；编译器已是 `compiler/vela.pkg` 工作区（8 包、38 模块、无拼接）；根仓库与 std/tools 尚未包化 | task-34 layout-dev（completed/merged）；task-36 Phase 1–3b 已合入（编译器 workspace 完成）；std/tools 包化与根 workspace 属 Phase 4 | 目录对齐与编译器模块化已完成；根仓库仍无 `vela.pkg`、std/tools 尚未包化；不是克隆其他语言的包格式；剩余偏差如实记录 |
| Lambda/闭包/函数式 | 一等函数、lambda、词法捕获、闭包作为参数/返回值/局部值 | 集成验证，`a157fa8`/`2e421a2`；lambda 正例与捕获正负例 | task-1 completed | 不可变按值捕获，无可变引用捕获、递归 lambda、async lambda；闭包环境无 GC |
| Python 语法糖 | 链式比较（中间操作数一次求值）、条件表达式、for-in、更多复合语法 | 集成验证：`5a15abb`/`7bf1d0f` 提供链式比较（52/53/54）与条件表达式；for-in 由迭代器协议负责 | task-2 completed | 数组值条件表达式尚被检查器拒绝；默认/关键字/可变参数、解包、更多推导式未分配 |
| 泛型/约束/traits | 真类型参数、约束/trait、静态实例化、泛型函数/类型/容器 | 集成验证，`98d7e52`/`6c25fd6`；泛型过滤 26/26，完整 419/419；节点 57 tparam/58 bound/59 targ/60 trait/61 impl（56 留给 for-in）；task-21 `Codec` 约束的泛型 `List[T]`/`Map[K,V]` 增长容器 | task-10 completed | 仅显式类型实参；无泛型 enum/method、trait objects/dyn、默认方法、supertrait、关联类型、泛型 impl/特化、const generics；单态化代码膨胀；泛型 struct 方法的返回类型在赋值上下文的 checker 检查有缺口（见 STD_AUDIT/task-21 文档）；`std.collections` 仍有 Box/Pair 值容器 |
| Result/Option/?/空值 | Result/Option 载荷、`?` 提前返回、非空类型、错误传播 | 集成验证，`ce38dd4`/`224bf47`；Option/Result 正例、嵌套 enum、拒绝例 | task-3 completed | 非空类型仍是 Option 概念，无真正 non-null 引用类型；`?` 无 From 转换、禁用于带 defer/errdefer 的函数；泛型 enum 尚缺；无 stdlib 组合子 |
| 模式匹配 | 嵌套解构、or-pattern、guard、enum 穷尽/可达性诊断 | 集成验证，`c797b5e`/`5a79392`；嵌套 enum、or、guard、穷尽性测试 | task-4 completed | 无 struct 解构、字面量模式、嵌套 or、限定变体受限；无绑定 `@`、切片模式 |
| 所有权/可变性/生命周期 | move/复制、借用冲突、mutability、生命周期/值语义 | 集成验证，`e4d8e33`/`84e0e00`；`5fa1d06` 把所有权遍历补到 `?`/条件/链式比较；参数移出、数组重新初始化正负例 | task-5 completed | 无引用类型 `&T/&mut T`、生命周期/返回引用、Drop、部分移动；`mut` 不是独占借用（可经非 mut 实参/形参下传），本切片不是内存安全证明；数组不能从函数返回/做 struct 字段；Buffer 等裸句柄仍靠约定 |
| Async/await/Future | `async def` 返回类型化 Future、`await` 类型传播、执行器/调度、错误/取消/超时/结构化并发 | 集成验证（task-18 基于 `f61a72a`/`77edfe5` 并合并 main `4a968b7` 的 selfhost raw-memory + FFI unsafe 边界；详见 `ASYNC_MODEL.zh-CN.md`）：typed `Future[T]`/`Promise[T]`/`Error` + `fail`、`async def`/`await`、`then`/`map`/`flat_map`/`recover`、`block_on`、`async def main`、lambda/闭包/具名 def 回调（含 closure-capture parity）；**新增** `cancel(p)` 协作取消（queued 立即拒绝+跳过 body、running 下一 await/结束点中止并递归级联子任务/自有 group、cancelled Error kind=1 可经 recover/then on_err 观察）与 Swift 式 `TaskGroup`（`group_new/adopt/cancel/wait`，首错自动取消兄弟并沿 group completion 传播，父任务正常/失败/取消均先清理等待自有 group）；compiled+interpreted parity 用例 `async_await`/`block_on`/`closure`/`cancel`/`group` 及 6 个拒绝例，含 64 queued 取消压力；单线程 FIFO 解释器 + C runtime/LLVM runner+trampoline，Promise 执行器 C 导出 18→11 | lambda-dev / task-9、task-18 completed（已合入 main） | 单线程协作式，不是并行 M:N/Send-Sync；async 方法（checker 明确拒绝）、`async lambda`（无语法）、`Array[Future[T],N]`/嵌套 Future、取消超时/原因枚举/task-local is_cancelled、group 结果流、阻塞 sync 调用取消检查点、长期运行记录回收/GC 仍缺；旧 worker-pool 原型不得再当完成；team/shasync2 已把等待/完成半边、observer/job runner `_setjmp` frame、取消级联、TaskGroup 记账与 `vl$promise_fulfill`/`vl$future_await`/`vl$block_on`/`vl$task_ctl` 全部迁入 LLVM 生成码，C async 导出为 0（原 `vela_llvm_runtime.c` 清空为 46 行说明、0 导出），详见 `RUNTIME_SELFHOST.zh-CN.md` 与 `ASYNC_MODEL.zh-CN.md`；`12f0a00` 已删除空的 `vela_llvm_runtime.c` 与 `vela_runtime.h`，当前无 C runtime 执行器（C async 导出 0）；仍非 M:N/Send-Sync，async 方法/async lambda 等仍缺（task-25 暂停；转入 P2.3） |
| 迭代器/生成器/推导式 | 可复用迭代器协议、for-in 消费迭代器、惰性 yield/生成器、推导式 | 集成验证，`f3466f7`/`c97dc3f`：结构协议 + `for x in expr`（数组/`str`/struct 迭代器/`iter()`）+ `std.iter`，节点 56；正负例 | task-11 completed | 无 `yield` 协程、推导式、`with`、泛型适配器；自定义 `next()`/`iter()` 协议未在泛型体内系统测试；字符串迭代仍是字节 |
| FFI 安全边界 | 能力化/显式 unsafe 边界、类型/ABI 校验、C 依赖最小化 | 集成验证（`e009a2f`/`531502e` 已合入 main `4a968b7`，与 selfhost/async 一起重建）：`unsafe extern c def` / `unsafe def` / `unsafe { ... }`（kind 62、flag 256）、调用点与函数值出口的 capability 检查、10 个 unsafe 正负测试、stdlib/LLVM shim 全部迁移；见 `FFI_BOUNDARY.zh-CN.md`；与 async 合并后 unsafe 过滤 10/10 | iterator-dev / task-13 completed（已入 main） | 无 capability 值/句柄生命周期、无模块级策略、无 unsafe 方法；`run_command`/shell 内建未门禁；ABI 仍仅标量+str；mem 安全封装仍裸地址 |
| 异常/错误模型与诊断 | 通用错误模型、来源/链、错误信息位置/恢复 | 部分：Option/Result + `?`；异步分支 typed `Error`/`fail` + `cancel`（kind=1 `cancelled`，`recover`/`then` 的 on_err 可读 kind/line/message 并恢复，TaskGroup 传播首个 failure/cancelled） | task-3/9/18 部分 | 无统一错误来源/链；stdlib 仍大量 bool/空串失败；panic 与 Result 未统一；异步取消是协作式，无超时/取消原因分类 |
| 标准库成熟度 | 泛型集合、IO/Reader/Writer、格式化、网络/DNS/TLS、时间、路径、解析/序列化、并发 | 部分：字节/编码/同步/迭代器/文本/泛型 Display/类型化内存流已合并；task-21 加 owned String/TextBuilder、Codec 型 List/Map、缓冲 FileReader/FileWriter 与文件 Result；其他域见上 | task-7/10/11/14/21 后仍无全面 owner | 无通用哈希 Map/Set/Deque/Heap、JSON/HTTP/TLS/时区/日志/测试框架/随机/压缩、文件元数据/异步 IO、自动 Drop；详见 STD_AUDIT、TEXT_FMT_IO、OWNED_TEXT_COLLECTIONS_FILEIO |
| 顶层语法补全 | 装饰器/上下文管理器、格式化说明符、异常处理糖、模块化包/重新导出等 Python 风格便利 | 未分配 | task-15 pending | 需以 Python 参考逐项建 conformance；不得只做关键字 |
| 内存安全/所有权后运行时 | 安全分配对象生命周期、越界/释放检查、并发安全、无泄漏 | 部分：ownership 前端规则 + O2 后 14 个安全/边界测试（`team/perf`）；仍有裸 `mem`/Buffer 别名 | ownership task-5 + perf task-16 completed | 当前 `mem`/Buffer 裸地址可别名；解释器路径缺 Buffer；ownership 不覆盖全部借用/生命周期；需与 runtime、Send/Sync 协同 |

## 当前并行队伍与已完成合并

- **已完成并合并**：task-1 lambda（`a157fa8`）、task-2 sugar（`5a15abb`/`7bf1d0f`）、
  task-3 types（`ce38dd4`/`224bf47`）、task-4 patterns（`c797b5e`/`5a79392`）、
  task-5 ownership（`e4d8e33`/`84e0e00` + `5fa1d06`）、task-6 concurrency
  （`3001a3b`/`ccfe2d1`）、task-7 stdlib（`08c212c`/`7146379`）、task-8 runtime
  切片（`b1bd3e6`/`6697b62`）、task-9 async（`f61a72a`/`77edfe5`；typed Promise/await/block_on + closure parity）、task-10 generics
  （`98d7e52`/`6c25fd6`）、task-11 iterators（`c97dc3f`/`f3466f7`）、task-16 perf
  （`113b06d`/`55e3f3a`）、task-13 FFI 安全边界（`e009a2f`/`531502e` 已合 main
  `4a968b7`；10 个 unsafe 测试、stdlib/LLVM shim 迁移）、task-14 text/fmt/IO
  （`9416b3e`/`ff93491`）、task-17 原生 seed/selfhost 切片（`e8c1c54`/`be771ce` +
  `e6d4748` 重生成；`f758522`/`0f64f31` 把 7 个 raw memory 导出迁入 LLVM、
  raw 33→26；C seed 已删但运行时/工具链债仍在）。
- **新增已完成并合入 main 的切片**：task-18 async 取消/TaskGroup（`0c8b412`/`a8005f8`）、
  task-20 pkg manifest/workspace/lock CLI（`a717e83`/`ccd86b8`，68 个 pkg 检查）、
  task-21 owned text/collections/文件 IO（`61187e7`/`5667c3a`）、task-22 BSS arena
  性能（`8a8666a`/`bb4c471`；配对 21/41 轮 matmul 中位数约快 37–38%，sieve 持平，
  报告 `PERFORMANCE_ARENA_BASELINE.md`）、task-23 typed raw pointers（`0c3465d`/
  `5f21551`）、task-24 examples 现代化 + README（`71286fb`/`9f66d98`，14 个示例）、
  task-17 host/startup/now 迁移（`1b2983f`；5 个 `vela_llvm_*` 导出迁为 LLVM
  `vl$argc/vl$arg/vl$env/vl$now` + globals，导出 39→34）。
  task-27（team/shos，2026-12-26）已把 OS 并发适配器 12 个 raw 导出（thread_spawn/join、
  lock_new/enter/leave/free、cond_new/free/wait/wake_one/wake_all、cpu_count）迁为
  LLVM 每模块生成的 `vl$os_*` internal helper（Win32 SRWLOCK + CONDITION_VARIABLE +
  CreateThread/WaitForSingleObject/CloseHandle/GetSystemInfo 直接调用），raw 24→12、总导出
  34→22，`vela_llvm_runtime.c` 1514→1489 行，`vela_runtime.h` 未改 1294 行；并按 lead
  批准沿用 team/refs 容量布局：NODE_MAX 139264→147456（`Array[int, 1474560]`、
  `lit/sty Array[int, 148480]`、MEM_LIBROOT 1580000）、token 262144→393216（tk 2359296、
  tkf/flt 393216），新链接源码 140,319 nodes / 262,033 tokens；过渡编译器引导后
  fixpoint 47,041,333 identical，seed 2,420,854 字节。
  team/shasync（2026-12-26）合并 main 3e3971b 后的 async/Promise 增量：把执行器前端 8 个
  raw 导出（async_set_file、promise_new、async_start、async_fail、then、map、flat_map、
  recover）迁为 LLVM 生成的 `vl$` internal helper（`ll_emit_async_helpers`）；执行器
  队列头尾/frame/深度/源文件名/当前 task 改为生成模块的 6 个 external `vl$async_*`
  globals（`ll_async_globals`，新增 shim `vshim_global_ext(_buf)`），C 半边 extern
  引用；生成 `vl$async_raise` 写 `frame->pending` 后 `longjmp` 进 C `va_run_job` 的
  `_setjmp`。保留 C 的 4 个 async 导出：promise_fulfill、task_ctl、future_await、
  block_on。合并后导出 **0 个 `vela_llvm_*` + 4 个 raw async = 4**（main 12）；
  `vela_llvm_runtime.c` 856 行、`vela_runtime.h` 956 行、`vela_llvm_shim.c/.h` 3851 行、
  `llvm_backend.vel` 13623 行 / LG 189 字段；容量沿用 shrt2 raised layout（176128 /
  1761280 / 177152 / MEM_NT2 3309568..3670016 / MEM_LIBROOT 1580000 / 393216），链接源
  158,244 nodes / 293,988 tokens；过渡种子引导后 fixpoint **49,139,526 identical**，
  seed 2,479,391 字节。
  team/shasync2（2026-12-26，本分支）：把最后 4 个 raw async/Promise C 导出迁入
  LLVM 生成 `vl$promise_fulfill`/`vl$future_await`/`vl$block_on`/`vl$task_ctl` 与
  `vl$async_*` internal helper（observer/job runner `_setjmp` frame/取消级联/TaskGroup/
  结构化完成），删除 `runtime/vela_llvm_runtime.c` 整个 C 执行器（856→46 行注释、0 导出），
  队列/frame 等 6 个 globals 改为模块私有；`_setjmp` 按 x64 隐藏第二参数（调用者 RSP，
  `llvm.stacksave.p0`）并标 `returns_twice`，新增 shim `vshim_type_array`/
  `vshim_fn_set_returns_twice`；导出面 4→**0**；另修正原 C 半边若干错误消息硬编码
  长度与真实字符串不符的问题。链接源码 169,188 nodes / 312,788 tokens；fixpoint
  **50,000,877 identical**、seed 2,511,160 字节、完整套件 460/0（868 captures）。
- **task-31（归档，已合入 main `12f0a00`）**：删除 `runtime/vela_runtime.h` 与空的
  `runtime/vela_llvm_runtime.c`，runtime object 不再生成/链接；`runtime/` 只剩 LLVM-C
  shim C（3925 行）；C++ benchmark 源与旧 benchmark `.ps1` 删除；build/test scratch
  移到仓内 `build/tmp` / `tests/.work/tmp`；seed 2,510,943 字节、fixpoint 49,987,412
  identical、460/0（868 captures）、checkrepo ok（1011 tracked files）。剩余债由
  task-32/33 接续并已完成/合并（见下方当前状态）。
- **历史状态（2026-12-28，main `6d0c60b`）——P0/P1 已合并，当时 task-36 为下一步**：
  - **task-32 shim-dev（completed/merged `6dee340`）**：LLVM-C shim C→Vela；`runtime/`
    与 `vela_llvm_shim.c/.h`（3925 行）、`tools/gen-shim-decls.ps1` 删除；新
    `compiler/src/llvm_shim.vel` 3,562 行手写 Vela、131 个 `unsafe extern c def`
    LLVM-C 入口、x64 ABI int 指针桥；最终树 C/C++ 跟踪源 0。
  - **task-33 bootstrap-dev（completed/merged `6d0c60b`）**：Vela-native
    build/test/check 工具（`tools/build.vel` 650、`check-repository.vel` 389、
    `tests/run_tests.vel` 892）；去掉 `cl.exe`/`vcvars`，改定位 MSVC/UCRT 库目录；
    PowerShell 只剩 `build.ps1` 52（stage0）、`seed.ps1` 38（gzip 编解码）、
    `tests/run.ps1` 26、`tools/check-repository.ps1` 37；`fetch-llvm.ps1` 193 可选；
    seed 2,551,645 字节、可复现；fixpoint 51,019,172、460/0（868 captures）、
    checkrepo ok 1013 tracked files。
  - **task-34 layout-dev（completed/merged `db1ea07`，最终 `6d0c60b`）**：Rust 风格
    目录结构——仓库 `benchmarks/`→`benches/`，`vela new` 脚手架 `src/`、`tests/`、
    `examples/`、`benches/`；保留 Vela 自有包管理器（`vela-pkg`、`vela.pkg`、
    `vela.lock`、`[dependency.<name>]`）；workspace fixture 仍用 `packages/`；
    PACKAGES/README/ARCH 路径已由 layout-dev 更新。
  - **task-35 docs-dev（completed/merged）**：ROADMAP 中英、本文件、SELFHOST_CLOSURE；
    本次按 `6d0c60b` 最终事实同步。
  - **task-36（当时由 arch-dev 接续）**：后续 Phase 1/2/3a 于 `592cf6a`、
    Phase 3b + 检查器一致性修复于 `2d84e00` 合入，编译器成为 8 包 38 模块
    workspace；task-36 整体仍 in_progress，当前剩余见上方状态基线。
  - **task-25 ref2-dev（当时暂停；后于 `c79dbc7` 重启并合入安全引用第一切片，
    第二切片 `de21926` 又合入返回引用/重借用/复合赋值/引用调方法；NLL/显式
    生命周期等仍未完成）**：安全 `&T`/`&mut T`、NLL/生命周期；raw pointers 不算
    安全内存模型。
  - **backlog（pending）**：task-19 编译速度（100× 目标、可复现口径与阶段剖析）；
    task-15 内建/诊断/语法补全。
- **历史状态（2026-12-29，main `2d84e00`）——当时 task-36 仍 in_progress；以下为当时记录**：
  - **已完成/合入**：P0/P1（task-32/33/34/35）、task-37（`765ebc9`）、task-36
    Phase 1–3b（`592cf6a`、`2d84e00`）；docs 同步已完成（本提交）。task-36 整体
    仍 in_progress，不得标完成；剩余见上方状态基线。
  - **下一步，按序**：llvm-sys typed ABI → task-25 完整内存模型（安全
    `&T`/`&mut T`、生命周期/NLL、`Drop`/部分移动；typed raw pointers 完整化；
    数组/`str`/`bytes` 切片视图；`std.mem` 裸地址收口；目前暂停未完成）→
    task-38 `std.sync`/`std.thread` 重做（RAII/Send-Sync/泛型通道/typed thread
    spawn）→ task-39 内存行为/base64 O(n²)/stdlib 线性构建审计 → task-40 完整
    语言设计基线 → task-19 构建/测试提速（`-Dev` 单代开发快路径已加：163s vs
    全量 ~5.5min，跳过 stage2 IR/fixpoint/seed 重打包/包构建冒烟，产物与已验证
    `2d84e00` stage2 字节一致，**不是验收门禁**；全量测试仍慢，并行测试/缓存
    待做；100× 未测未达）→ task-15 内建/诊断/语法 backlog。
  - **仍开放的大缺口**：task-36 剩余（`interp_exec` 2,202、`lower_expr` 2,163、
    `generics` 2,125、`parse_grammar` 2,072、`resolver` 2,022 五个 >2k 行模块与
    三个 SCC 簇；共享 VM/表/全局状态；import/pub 仍是词法级近似；`VM`/`Ctx`/`LG`
    字段全 `pub`、无 `pub(package)`；编译器 `llvm_shim` 仍 x64 int 指针 ABI
    （typed `llvm-sys` 未做）；无增量/并行编译；std/tools 包化与根 workspace）。
    task-25：无安全 `&T`/`&mut T`、生命周期/NLL、`Drop`/部分移动；typed raw
    pointers 仅标量 pointee、无 provenance，越界/悬垂/双重释放仍是未检测 UB；
    安全 `std.mem` 暴露裸 `int` 地址；数组/`str`/`bytes` 切片视图缺失（只有 `str`
    的 `s[a:b]`/`s[a:]`）。task-38：channel 仍 `int` token、`Mutex`/`Condvar` 是
    Copy typed handle 且公开 `to_word`/`from_word`（不安全）、`std.thread` 仅
    `(int) -> None` 单字入口、typed handle 无法跨线程。task-39：`base64_encode`
    O(n²)、Vela concat malloc 不释放（100KB→~9GB，已发生内存耗尽死机）。task-40：
    宏/注解/元编程/条件编译/`import *`/re-export/`pub(crate)`/模块接口/泛型 trait
    完整形态/切片等无完整设计基线。task-19：全量 build ~5.5min + 全量 tests
    ~10min，100× 未测未达。task-15：内建/诊断/语法补全。
  - **框架**：在这些完成前，不得声称 Vela 比 Rust 安全、生产成熟或 100× 达成；
    不得把 8 包 workspace 说成最终架构（当时为 8 包；llvm-abi 后为 9 包）。每次
    切片按新数据同步本文件、ROADMAP、SELFHOST_CLOSURE（C 源/extern 数、模块结构、
    fixpoint、测试、seed hash、tracked files）。

- **当前状态（2026-12-30，main `6590f11`）——详细实测基线见上方“状态基线”**：
  - **已完成/合入**：P0/P1（task-32/33/34/35）、task-37（`765ebc9`）、task-36
    Phase 1–3b（`592cf6a`、`2d84e00`）、llvm-abi（`eba68d9`，typed `llvm_sys`、
    9 包 DAG、模块私有 raw extern）、ptr-model（`c4d0c86`）、task-40 语言设计基线
    （`7a21b21`，11 域 241 条机制、P0 42/P1 140/P2 59、19 个提案）、task-39 第一
    切片（`2581dd1`，encoding/str/path 线性化；8 KiB 651.2 MB/385ms → 2.68 MB/
    17ms；新 100 KiB 42ms/8.5MB）、safety-api 第一切片（`7ea5821`）、safe-refs
    第一切片（`c79dbc7`）、task-19 的 `-Dev`/`VELA_NO_OPT`/`-Shards N`、safe-refs
    第二切片（`de21926`）、仅 Vela 的内容哈希构建/测试缓存（`f777fa3`）、工具链
    size 档（`01d8e3f`，`74d2b61`/`37a996e`/`92714b4`）、脚本源码减半
    （`88165cd`/`6590f11`）。
  - **仍开放**：task-36 in_progress（5 个 >2k 行模块：interp_exec 2,300、lower_expr
    2,296、generics 2,167、parse_grammar 2,109、resolver 2,058 与 SCC 簇、共享
    VM/表/全局状态、import/pub 词法近似、`VM`/`Ctx`/`LG` 字段全 `pub`、无
    `pub(package)`、`llvm_shim` 内部 int 句柄表/状态块与 `abi_bridge.vel`、std/
    tools 包化与根 workspace、增量/并行编译）；task-25 in_progress（安全引用第一、
    第二切片完成但远未完整：NLL/显式生命周期参数（`'a`）、多输入引用消歧、引用
    字段/聚合/闭包/全局、方法返回引用、引用与 raw pointer/FFI 转换、Send/Sync/async
    引用、Drop/部分移动、provenance/边界/UB 检测、数组/`str`/`bytes` 切片视图、
    根绑定借用粒度；安全引用仍保守，不可宣称比 Rust 安全）；task-38 未完成
    （RAII/Drop/guard、`Mutex<T>`+poisoning、Send/Sync、泛型 Sender/Receiver、
    typed thread spawn、M:N；safety-api 已收紧 safe 入口但 unsafe 内部无运行期
    检查）；task-39 仍开放 runtime `ll_concat_into` malloc 不释放/arena 回收、
    std 其他 O(n log n) 复制、分配统计/上限/OOM、compiler 内部拼接热点；task-19
    剩余：脚本源码已减半（`88165cd`/`6590f11`，四项 5,636 行/203,676 B → 2,717 行/
    99,734 B，保留 48.2% 行/49.0% 字节；**不是代码量减半**：纯代码行 4,744→2,698
    −43.1%，注释 572→19、空行 320→0、2 空格缩进）、小工具减半受静态 CRT 地板
    限制、冷构建耗时（size 档完整稳态约 428s，原 O2 约 276s）、增量模块/前端缓存、
    并行 lowering/构建；100× rustc 未测未达；`-Dev` 88s（size 档）、热实测
    （`team/scripts-core` 分支）`build\build.exe -Quiet` **0.78–1.1s**、热全量
    测试 **1.0s**，经未改 PowerShell stage0 `tools\build.ps1 -Quiet` 热全量
    **3.3s**（未达 100×/2.5s；此前 `92714b4` 的 0.56s/0.76s/1.10s 与
    2.79–4.13s 约 80–95× 为历史）；**size 档未达减半**（compiler 4,976,128 B，
    −40.85%；seed 1,767,303 B，−35.03%；vela-pkg.exe 345,600 B）；task-15
    backlog。**task-40 已完成**（基线存在，宏/注解/cfg/const eval/`import *`/
    re-export/分组导入/`pub(crate)`/模块接口/prelude/完整 trait/切片等仍未实现）。
  - **当前门禁**：fixpoint **54,736,467 bytes identical**；全量 **570 passed /
    0 failed（570 checks，1,010 captures，含 `selfhost_fixpoint`）**，真实全量两次
    570/0；`checkrepo` ok（**1,281 tracked files**）；C/C++ 跟踪源 0；ignored 0；
    LLVM-C 为 **129** 个私有 extern/typed 包装；seed **1,767,303 字节**（SHA-256
    `DE0CFCD8C6CCA5795E78EEC64481C617B48C74407267211E2D5F3FD21D217D4D`），解压
    `build/vela.exe` **4,976,128 字节**（SHA-256
    `D2DDA0D37EBD3BACDAA2E45DDFD20D692F87B934FE41CDEC17DB76A2627E57E5`）。
    旧数字 460/0、462/0、480/0、487/0、517/0、546/0、974 captures、51M/52M/54,242,435
    fixpoint、旧 seed、8 包、130/125 extern、`llvm_c.vel` 仅作历史。
  - **框架**：不得声称 Vela 内存安全、比 Rust 安全、生产成熟或 100× 达成；不得把
    9 包 workspace 说成最终架构；不得把 `-Dev`/`VELA_NO_OPT` 当验收门禁；严格
    边界（LLVM-C/OS ABI、预编译 seed stage0、PowerShell stage0/gzip、MSVC/UCRT
    库、内部 int 桥）仍存在。

## 从既有审计补记、历史记录与 backlog（不冒充在开发）

- **task-13**（completed）：FFI 安全边界切片已交付并合入 main `4a968b7`
  （`e009a2f`/`531502e`）；10 个 unsafe 测试全绿；capability 值/句柄生命周期、
  模块级策略、unsafe 方法仍属缺口。
- **task-14**（completed）：已交付 `std.text`/`std.fmt`/`std.io` 切片；task-21 已补 owned growable `String`/`TextBuilder`、`List`/`Map` 与缓冲文件句柄/Reader/Writer；f-string Display 迁移仍未做。
- **task-21**（stdlib-dev，已验证合并入 main 前切）：move-only `token` + runtime 句柄表；`std.text.String`/`TextBuilder`、`std.collections.List[T: Codec]`/`Map[K: Codec,V: Codec]`、`std.io.FileReader`/`FileWriter`（缺失 vs 空 Result、8 KiB 缓冲读写）；双引擎用例 `owned_text`/`io_file`/`collections_grow`/`runtime_handle_growth` + 拒绝例 `own_string_copy`/`std_private_owned`/`list_refuse_no_codec`；无自动 Drop、Map 线性、无 f-string Display/异步 IO；详 `OWNED_TEXT_COLLECTIONS_FILEIO.zh-CN.md`。
- **task-15**（pending）：内建函数表清理/错误与诊断统一/语法补全 backlog：
  内建迁到类型化 stdlib，`defer`/`errdefer` 围绕 Result 重整，并补齐
  default/keyword/varargs/splat、推导式/装饰器/上下文管理器、字面量/运算符/切片
  表面和 typed parallel-for/结构化迭代。
- **task-17**（已归档为 completed，2026-12-28；以下保留历史详情；剩余 LLVM-C shim C、
  工具链/seed 由 task-32/33 接续并已完成/合并）：原目标为移除其余 C runtime 语义 helper、
  bootstrap 种子与 PowerShell/LLVM 工具链依赖。2026-12-26 切片已移除
  1.93MB 生成 C 编译器 seed 与 old-emitter→C 引导路径（改为 LLVM 构建的原生
  种子 `vela-seed.exe.gz` 解压引导，见 RUNTIME_SELFHOST）；同日 memory 增量把
  raw memory 7 导出迁入 LLVM 生成 helper（raw 33→26）并清掉头文件中无调用者的
  旧 memory/future/args/dispatch 静态 helper（header 1556→1269 行）。task-18
  再合并 async 取消/TaskGroup 与 FFI 边界：5 个控制导出合并为 `vela_task_ctl`，
  Error 3 访问器移入 LLVM 读固定布局，raw 26→24（`vela_llvm_runtime.c` 1057 行），
  最终导出面 12 个 `vela_llvm_*` + 24 raw `vela_*`；重新打包原生 seed
  2,341,257 字节，fixpoint 45,379,506 identical。仍剩 thread/lock/condvar 与
  async 导出、C runtime/shim 语义（`vela_runtime.h` 1269 行）、预编译种子最小化与
  PowerShell/LLVM/MSVC 工具链。team/selfhost 增量（合并 ccd86b8）：把 typed raw-pointer 引入的 9 个
  `vela_ptr_alloc_*`/`vela_ptr_null_*`/`vela_ptr_sum_i64` C 导出改为 LLVM 生成 internal helper
  （`vl$ptr_alloc_*`/`vl$ptr_null`/`vl$ptr_sum_i64`，仅 UCRT malloc 外部），实测 raw 33→24，
  `vela_llvm_runtime.c` 1101→1063 行，最终 seed 2,390,761 字节，fixpoint 46,397,213 identical。
  team/selfhost 再接增量（合并 5667c3a / task-21 rt 表与 BSS arena `vela_bss_arena[256MB]`）：
  host/startup 5 个 `vela_llvm_*` 导出（set_args/argc/arg/env/now）迁为 LLVM 生成
  `vl$argc`/`vl$arg`/`vl$env`/`vl$now` + 入口写 `vela.host.argc`/`argv` globals（外部仅
  UCRT getenv/strlen、kernel32 GetSystemTimePreciseAsFileTime），实测 `vela_llvm_*` 15→10、
  raw 24 不变、总导出 39→34，`vela_llvm_runtime.c` 1533→1514 行，最终 seed 2,412,252 字节，
  fixpoint 46,880,841 identical。
  team/selfhost 再接增量（合并 main 1a9e590 / file-process IO）：5 个 `vela_llvm_*` 导出
  （read_text/write_text/run_command/file_remove/file_rename）迁为 LLVM 生成
  `vl$read_text`/`vl$write_text`/`vl$run_command`/`vl$file_remove`/`vl$file_rename`
  （外部仅 UCRT stdio + system 与 Win32 RemoveDirectoryA/DeleteFileA/MoveFileExA），
  `vela_llvm_*` 10→5、raw 24 不变、总导出 34→29；清掉 header 中已无调用者的 host/file
  静态 helper（header 1294→1037 行），`vela_llvm_runtime.c` 1514→1475 行；因编译器源码增长
  触顶 token 262,144 / 节点 139,264，采用 parked 容量布局（token 393,216、NODE_MAX 147,456、
  nd 1,474,560、lit/sty 148,480、MEM_LIBROOT 1,580,000、flt/tkf 393,216），seed 2,419,323 字节，
  fixpoint 47,066,017 identical；全量 460/460、`selfhost_fixpoint` 通过。
  team/shos 合并 main 587aafd 后再接 task-27：OS 并发适配器 12 个 raw 导出
  （thread_spawn/join、lock 4、cond 5、cpu_count）迁为 LLVM 生成 `vl$os_*` internal helper
  （Win32 SRWLOCK/CONDITION_VARIABLE/CreateThread/WaitForSingleObject/CloseHandle/
  GetSystemInfo 直接调用），raw 24→12、`vela_llvm_*` 仍 5、总导出 29→17，
  `vela_llvm_runtime.c` 1475→1450 行；合并树 fixpoint 47,227,645 identical，seed 2,426,056 字节。
  team/shrt-rest（2026-12-26）合并 main 12f24e3 后完成 rt 句柄表收口：删最后 3 个
  `vela_llvm_*`（rt_new/rt_int/rt_text）与 8 个 static `vela_rt_*`（map_errno/set_errno/
  pack/find/alloc_slot/retire/buf_reserve/copy_str）→ LLVM 每模块生成 `vl$rt_*`
  internal helper（slot 表/空闲列表/generation/锁/TLS 错误字用 `vela.rt.*` 私有
  globals、SRWLOCK + Win32 TlsAlloc/TlsGetValue/TlsSetValue；外部仅 UCRT
  malloc/realloc/free/memcpy/memset/memchr、stdio、`_errno`），与 main 的 arena/IO/OS
  生成 helper 同树（LG/ll_zero 174 字段；`ll_emit_host_helpers` → `ll_emit_os_helpers` →
  `ll_emit_io_helpers` → `ll_emit_arena_helpers` → `ll_emit_rt_helpers`），`vela_llvm_*`
  3→0、raw 仍 12、总导出 15→12，`vela_llvm_runtime.c` 1415→959 行（50,806→36,613
  字节）、`vela_runtime.h` 956 行（39,074 字节）不变；容量 NODE_MAX 147456→176128
  （nd 1761280、lit/sty 177152、MEM_NT2 3309568），合并源码 154,481 nodes / 287,223
  tokens，新 seed 2,462,344 字节，fixpoint 48,758,119 identical；全量 460/460、
  `selfhost_fixpoint` 通过（详见 RUNTIME_SELFHOST.zh-CN.md）。

当前（`6590f11`，2026-12-30）：P0/P1 已合并（task-32/33/34/35 completed）；task-37
已合并（`765ebc9`）；task-36 Phase 1–3b 已合并（`592cf6a`、`2d84e00`），llvm-abi
（`eba68d9`）之后为 9 包，**task-36 整体仍 in_progress**，不得标为完成；task-25
in_progress（safe-refs 第一、第二切片 `c79dbc7`/`de21926` 已合入，仍远未完整）；
task-38 未完成；task-39 第一切片已落、其余开放；task-40 已完成（`7a21b21`）；
task-19 进行中（`-Dev` size 档 163s → 88s、`VELA_NO_OPT` 仅 dev、`-Shards N`
6 shards 570/0 冷约 136–181s；内容哈希构建/测试缓存 `f777fa3` 已合入——热实测
（`team/scripts-core` 分支，脚本重构后）`build\build.exe -Quiet` **0.78–1.1s**、
热全量测试 **1.0s**，经未改 PowerShell stage0 `tools\build.ps1 -Quiet` 热全量
**3.3s**（未达 100×/2.5s；此前 `92714b4` 的 0.56s/0.76s/1.10s 与 2.79–4.13s 约
80–95× 为历史）；size 档 `01d8e3f` 已合入但未达减半——compiler
4,976,128 B（−40.85%）、seed 1,767,303 B（−35.03%）、vela-pkg.exe 345,600 B，
稳态完整构建约 428s；**脚本源码已减半**（`88165cd`/`6590f11`：四项 5,636 行/
203,676 B → 2,717 行/99,734 B，保留 48.2% 行/49.0% 字节；**不是代码量减半**：
纯代码行 4,744→2,698 −43.1%，注释 572→19、空行 320→0、2 空格缩进；小工具减半
受静态 CRT 地板限制）；增量模块/前端缓存、并行 lowering/构建未做；100× 未测
未达）；task-15 backlog。
不因用户举例才补，也不因进度表述而把未开始/进行中写成已完成。自举收口完成后，
剩余的 FFI/OS 边界（`llvm_sys` typed ABI 已落第一切片，但 `llvm_shim` 内部 int
句柄表/状态块、`abi_bridge.vel`、7 个 `vela_mem_*` int 地址、`std.sys` 47 个
extern 仍是 x64 int 指针 ABI；std 47 extern 全部在 `sys/windows.vel`，`std.sys`
仍是 std 模块、Windows-only）、PowerShell stage0/编解码、MSVC/UCRT 库目录、
预编译 seed stage0 必须继续在文档中如实列为未清除。

## 验收规则

1. 每项必须有正面与负例 conformance、边界/资源测试，并在解释器与 LLVM 路径一致；
2. 独立 worktree 提交 -> lead 审阅/合并 -> 主树重建（`tools/build.ps1`；
   种子用 `-RegenerateSeed` 重生成；`link-compiler.vel` 已删除）-> 完整套件全绿；
3. 任何 parser-only、单一后端、固定槽、只能特定类型/特定数量工作的实现都退回；
4. 合并时同步解决文档/manifest/生成代码冲突，并提交最终 bootstrap 种子；
5. async/await 对外先讲清 `async def` / `await` / `block_on` 三件事，Promise
   链式组合子（map/flat_map/then/recover）是可选项，不作为理解门槛；
6. 自举/布局/后续切片必须额外报告并核对：剩余非 Vela 文件与外部依赖、FFI 债
   （extern 数量/ABI）、seed 大小与 SHA-256、fixpoint、完整套件（当前 570/0，
   1,010 captures 或更多且无回退）、checkrepo 与 tracked files；严格口径见
     `SELFHOST_CLOSURE.zh-CN.md`。本文件与 ROADMAP 已记录 `6590f11` 的当前事实
   （P0/P1 + task-37 + task-36 Phase 1–3b + llvm-abi + ptr-model + task-40 +
   task-39 第一切片 + safety-api + safe-refs 第一切片 + safe-refs 第二切片 +
    内容哈希构建/测试缓存 + size 档 + 脚本源码减半已合入；size 档未达减半、
    脚本源码减半非代码量减半）；
   不得把 PowerShell
   stage0/编解码、MSVC/UCRT 库目录、预编译 seed stage0 或仍存在的内部 int 桥
   （`llvm_shim` handle 表/状态块、`abi_bridge.vel`、`vela_mem_*` int 地址、
   `std.sys` 的 x64 int 指针 ABI）说成已清除；task-36、task-25 仍 in_progress，
   不得写成已完成；不得把 `-Dev`/`VELA_NO_OPT` 开发快路径当作验收门禁。
