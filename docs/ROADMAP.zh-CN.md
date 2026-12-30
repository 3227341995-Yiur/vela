# Vela 路线图与测量目标

Vela 是一门新语言，不对 0.1 原型承担兼容义务。它应当**像 Python 一样简单易用**，
同时在原生性能、并发、安全与编译速度上具备竞争力。本路线图取代历史计划和会话
记录，严格区分实测基线、已完成里程碑、下一步工作与目标；未完成的事项不写成已完成。

## 0. 当前状态与实测基线（main `6590f11`，2026-12-30）

`2d84e00`（2026-12-29）已合并（历史基线保留）：

- **P0 完全自举收口**（task-32、task-33）与 **P1 Rust 风格项目/包目录结构**
  （task-34）；task-35 完成了对应文档。
- **task-37 stdlib sys/PAL 收口**（`765ebc9`）：`library/std/src` 的 **47 个
  `unsafe extern c def`** 全部集中到 `sys/windows.vel`，`net`/`mem`/`sync`/
  `thread`/`fs` 业务模块 0 extern；`std.sys` 是 typed PAL 门面，但仍是 std 模块、
  Windows-only，不是独立 `vela.pkg` 包。（safety-api 之后“业务模块无 unsafe”
  的说法已不成立，见下。）
- **task-36 Phase 1–3b**（Phase 1/2/3a 于 `592cf6a`；Phase 3b 的
  checker/interpreter/parser/llvm_shim 拆模块、import/pub 精度收口、dbg 查找
  修复、检查器类型一致性修复与 vela-pkg 数组缓冲 128→512 已并入 `2d84e00`）：
  编译器从 13 个扁平拼接文件变为 `compiler/vela.pkg` workspace，`tools/link-compiler.vel`
  已删除。检查器修复使 typed handle 不再被 `int` 冒充、async 调用返回
  `Future`、`*mut T → *const T` 参数可接受、extern 诊断保留；新增负向测试
  `call_arg_int_for_handle`、`handle_value_to_int`。

`2d84e00` 之后（截至 `6590f11`）合入：

- **llvm-abi**（`eba68d9`，含 `143cc13`/`94ab5f2`）：新增独立叶子包
  `compiler/pkgs/llvm_sys`——12 个 opaque 句柄空 struct（`LLVMContext` 等）+
  **129 个私有 LLVM-C `unsafe extern c def`**（llvm-abi 时为 125，size 档
  `37a996e` 为 `iroutliner` 新增 `LLVMGetFirstFunction`/`LLVMGetNextFunction`/
  `LLVMCountBasicBlocks`/`LLVMGetValueName2` 4 个；按 LLVM 23.1.1 头文件逐项
  核对；旧文档 130/123 计数有误）+ 129 个 typed `pub unsafe def llvm_c_*` 包装；
  7 个 `vela_*` 原始内存 helper 放进 `llvm_sys/src/vela_mem.vel`（`vela_mem_*`，
  仍是 int 地址）。`llvm_shim/src/llvm_c.vel` 删除；`llvm_shim/src/abi_bridge.vel`
  是 shim 内部 int 句柄/状态块 ↔ typed 句柄的唯一转换层（`ptr_from_int`/
  `ptr_to_int` 仅此文件；`sh_llvm_c_*` 129 个一调用转发 + `sh_out_int`）；
  `llvm_shim.vel` + `shim_helpers.vel` 仍是 92 个 `unsafe def vshim_*`（87 个
  `pub`）；`llvm_backend` 不直接依赖/导入 `llvm_sys`（DAG：
  `llvm_backend → llvm_shim → llvm_sys`）；driver 仍有单个私有 `_exit` raw extern；
  `llvm_shim`/`llvm_backend`/其它包 0 个 raw extern。语言级补齐了多文件
  `unsafe extern c def` 按模块私有（`name$<file>`，后端擦除后缀恢复 C 符号）、
  C 原型命名与符号恢复。编译器成为 **9 包 DAG**：core、lexer、syntax、sema、
  interp、llvm_shim、llvm_sys、llvm_backend、driver。**剩余 FFI 债**：
  `llvm_shim` 内部 handle 表/状态块仍是 int、`abi_bridge.vel`、7 个 `vela_mem_*`
  仍是 int 地址、`size_t` 等仍按 x64 int、无所有权/生命周期句柄类型、无 32 位/
  非 Windows；I-06/I-07 完整项未完成。
- **ptr-model**（`c4d0c86`，含 `c543a96`）：typed raw pointers 切片补齐全 pointee
  （bool/f32/struct/array/嵌套/函数/泛型等）、`addr_of` place、alloc/realloc/
  memcpy/alignment/cast 与泛型交互；详见 [MEMORY_MODEL.zh-CN.md](MEMORY_MODEL.zh-CN.md)。
  仍无 provenance/边界/UB 检测，不能当作安全引用。
- **task-40 完整语言设计基线**（`7a21b21`，`dc591de`）：
  [LANGUAGE_DESIGN_BASELINE.zh-CN.md](LANGUAGE_DESIGN_BASELINE.zh-CN.md) 记录
  **11 域 241 条机制、P0 42 / P1 140 / P2 59、19 个提案**；宏/注解/cfg/const eval/
  `import *`/re-export/分组导入/`pub(crate)`/模块接口/prelude/完整 trait/切片等
  仍是结构性空白（已有基线，不等于已实现）。
- **task-39 第一切片**（`2581dd1`，`5ae8a03`）：encoding/str/path 线性化（base64/
  hex/percent/utf16/utf32、replace/upper/lower/repeat/pad_left、path.normalize）；
  8 KiB encoding 峰值 **651.2 MB / 385ms → 2.68 MB / 17ms**；新 100 KiB
  **42ms / 8.5MB**；旧 base64 100 KiB 理论 8.89GB。仍开放：runtime
  `ll_concat_into` malloc 不释放/arena 回收、std 其他 O(n log n) 复制、分配统计/
  上限/OOM、compiler 内部拼接热点。
- **task-19 进展**：`-Dev` 单代开发快路径；环境 `VELA_NO_OPT=1` 配 `-Dev`/
  `-TestOnly` 跳过 O2（仅 dev；输出未优化，不能用于验收；未优化编译器解析大型源
  会栈溢出，测试验收必须用正常 O2 编译器）；`-Shards N` 并行测试
  （`tests/run_tests.vel` 参数 `<shard> <count>`，path hash 分片、fixpoint 独占
  最后 shard、每 shard 独立 capture/summary/`.done`；`tools/build.vel` 生成 batch、
  后台启动、等待、聚合日志；`-UpdateDigests`/`-Filter` 仍串行）。`-Dev` size 档
  实测 163s → 88s（O2 时 82s、97s，热机 56s 等为历史；随机器/负载变化，不固定
  引用单一数字）；**6 shards 全量 570/0 冷实测约 136–181s**（旧 546 时 136–163s、
  串行约 496s/500s 为历史）。**内容哈希构建/测试缓存已合入**（`f777fa3`，纯
  Vela，位于 `tools/build.vel`）：缓存键含 64 位 FNV 双哈希、`VELA_NO_OPT`/
  `VELA_STD`/`VELA_SELF`/生效的 `VELA_SIZE_OPT` 档等，失败不缓存，`-Filter`/
  `-UpdateDigests` 永远真跑，`VELA_NO_CACHE=1` 绕过；热实测（`team/scripts-core`
  分支，脚本重构后）：`build\build.exe -Quiet` **0.78–1.1s**、热全量测试
  **1.0s**；经未改动的 PowerShell stage0 `tools\build.ps1 -Quiet` 热全量构建
  **3.3s**。**100× 目标仍未达**（PowerShell stage0 未到 100×/2.5s；瓶颈=
  inflate seed 0.46s + 用 seed 重编译 `build.vel` 约 1.5–2s + 缓存命中约
  0.8–1.1s + PS 启动/复制 DLL；未把逻辑塞进 PowerShell）。此前 `92714b4` 实测
  （`build.exe` 0.548–0.611s 中位 0.56s、`build.exe -TestOnly -Shards 6 -Quiet`
  0.71–0.80s 中位 0.76s、`tests\run.ps1 -Quiet -Shards 6` 中位 1.10s、stage0
  2.79–4.13s 中位 3.1–3.6s 约 80–95×）保留为历史；真实全量两次均为 570/0
  （1,010 captures）。**脚本源码已减半**（详见下一条）；小工具减半仍受静态 CRT
  地板限制。缓存未实现/未声称的：增量模块/前端缓存、并行 lowering/构建；冷构建
  仍是全量（size 档完整稳态构建约 428s）。
- **safety-api 第一切片**（`7ea5821`，`1c98792`）：`std.mem` 的 `block/release/
  load_i64/store_i64/load_byte/store_byte/copy/fill` 改 `unsafe def`；`std.sys`
  对应 8 个 `mem_*` unsafe；`std.bytes` 裸访问 `text_at/store_text/load_u8/
  store_u8/append_bytes` unsafe，`Buffer` 加私有 token 变 move-only；`std.sync`
  `Channel` 改为不透明 typed handle（私有 int raw、无安全构造/codec、invalid
  安全返回错误）；`channel_to_word/from_word`、mutex/condvar codec、
  `channel_free/mutex_free/condvar_free`、`mutex_unlock`、`condvar_wait`、
  `thread.join`、`net.shutdown` 等改 `unsafe def`；`mutex_lock`/wake/`spawn`/
  `close_socket` 仍安全。unsafe 内部仍无运行期边界/悬垂/double-free/数据竞争
  检查；RAII/Drop/guard、`Mutex<T>`+poisoning、Send/Sync、泛型 Sender/Receiver、
  typed thread spawn、M:N 全部仍是 **task-38 未完成**。
- **safe-refs 第一切片**（`c79dbc7`，`dc521bb`/`cf9094d`/`70208fd`）：语法/类型
  `&T`/`&mut T`、`&place`/`&mut place`、`*r` 读、`*r = v`/`(*r).f = v`/
  `(*r)[i] = v` 写；函数参数可引用；保守词法借用检查（共享可并存、可变独占、
  借用期间防写/移动/再借用；共享/可变冲突、非 mut 取 `&mut`、通过 `&T` 写、
  从引用移出、返回引用、引用字段/数组/临时借用/闭包捕获/调用实参别名冲突等
  拒绝）；`&T` Copy、`&mut T` move-only；解释器 `interp_ref.vel` + LLVM 双路径
  一致；5 个 run + 24 个 refuse 测试（`ref_*`）。
- **safe-refs 第二切片**（`de21926`，`fedf774`，task-25 phase 2）：**返回引用**
  （函数恰好一个引用参数时的单输入生命周期省略）、`&*r`/`&mut *r` 重借用、
  `*r += v` 复合赋值、通过引用调方法（自动解引用）；`check_ref.vel` 等落地，
  测试变为 **11 个 run + 42 个 refuse** 引用用例；全量 **570 checks（1,010
  captures）**，解释器/LLVM 双路径一致。**仍缺**：NLL/最后使用分析、显式
  生命周期参数（`'a`）、多输入引用消歧、引用字段/struct/enum/数组/闭包/全局
  聚合、方法返回引用、引用与 raw pointer/FFI 转换、Send/Sync/async 引用、
  `Drop`/部分移动、provenance/边界/UB 检测、数组/`str`/`bytes` 切片视图（只有
  str 的 `s[a:b]`/`s[a:]`）。借用是根绑定粒度（`&mut s.a` 与 `&s.b` 冲突）；
  安全引用仍保守，**不可宣称比 Rust 安全**。**task-25 仍 in_progress/未完成**，
  不得声称内存安全、比 Rust 安全或生产成熟。
- **size 档**（`01d8e3f` 合入 `team/size`，`74d2b61`/`37a996e`，`92714b4` 把
  生效的 `VELA_SIZE_OPT` 档计入构建/测试缓存键）：`VELA_SIZE_OPT=oz|os|off`，
  默认 `oz`——LLVM 23 无 `-Os`/`-Oz` 管线级别，改为 `default<O2>` + 每函数
  `optsize`/`minsize` + 除 `main` 外 internal linkage + `globaldce` + 两遍
  `iroutliner`；用户程序 `vela build/run` 仍默认 `default<O2>`，`-Dev` 自编译
  保持 O2，fixpoint 比较的是两代默认 O2 IR。**未达减半**：compiler.exe/
  vela.exe 8,412,672→**4,976,128 B（−40.85%，59.15%）**；seed gz
  2,719,827→**1,767,303 B（−35.03%，64.97%）**；build.exe 217,600→195,584
  （−10.1%）；vela-pkg.exe 586,752→**345,600 B**（−41.1%；脚本减半使 size 档产物
  由 418,816 进一步降到 345,600，其余工具二进制不变）；check-repository.exe
  180,224→172,544（−4.3%）；run_tests.exe 209,408→191,488（−8.6%）；
  vela-lexer.exe 270,848 未变（不在清单）。size 档全量 **570/0（1,010
  captures）**、fixpoint **54,736,467 字节一致**、seed 稳态重生成可复现、
  checkrepo ok（1,281 tracked）。代价：size 档完整稳态构建约 **428s**（过渡
  约 498s；原 O2 约 276s；自编译 size 档 262–311s vs O2 63–86s，主要花在两遍
  `iroutliner`）；`-Dev` 88s。
- **脚本源码减半**（`88165cd` 合并 `team/scripts-core`、`6590f11` 合并
  `team/scripts-pkg`）：`tools/build.vel` 1,628 行/59,524 B → **815 行/30,072 B**
  （−49.9% 行/−49.5% 字节）、`tests/run_tests.vel` 994 行/36,359 B →
  **406 行/15,167 B**（−59.2% 行/−58.3% 字节）、`tools/check-repository.vel`
  524 行/18,127 B → **254 行/10,488 B**（−51.5%/−42.1%）、
  `tools/vela-pkg.vel` 2,490 行/89,666 B → **1,242 行/44,007 B**
  （−50.1%/−50.9%）；四项合计 5,636 行/203,676 B → **2,717 行/99,734 B
  （保留 48.2% 行/49.0% 字节，总行数与字节均 ≤50%）**。**不是代码量减半**：
  纯代码行（非空、非 `#` 注释）4,744 → 2,698（−43.1%；build 1,318→812、
  check-repository 436→251、run_tests 737→404、vela-pkg 2,253→1,231），注释行
  572 → 19（build 214→3、check-repository 56→3、run_tests 194→2、vela-pkg
  108→11），空行 320 → 0，缩进压到 2 空格（偏离其余 Vela 代码的 4 空格风格，
  已知 tradeoff）。总行数/字节达标（≤50%）由代码行 −43.1%、注释大幅精简
  （572→19）与空行/缩进压缩共同构成，**不是代码量减半**。功能/逻辑/CLI/输出/
  退出码不变；验证（两条分支各自与合并树）：默认 size 档完整构建
  fixpoint **54,736,467 字节一致**、全量 **570/0（570 checks，1,010 captures）**、
  `check-repository` ok（**1,281 tracked**）、`vela-pkg` 新旧 exe 对
  `tests/fixtures/pkg` 全部 **60/60** 例 stdout/stderr/退出码逐字节一致
  （`pkg_cli` 70 项断言通过）、`build.vel` 对多个过滤集输出与旧二进制一致、
  `-Dev`/`VELA_SIZE_OPT=off` 缓存键 miss/hit 正确、批处理临时文件落在
  `build\_*.bat`（不再写仓库根）；自指 golden 仅更新
  `tests/golden/digests.txt` 的 `lex run_tests`/`parse run_tests` 两行
  （263654113→332663025、176696448→170784957），其余 60 条摘要不变；缓存/
  `-Shards`/`-UpdateDigests`/size 档行为保持。

**task-36 仍为 in_progress，不得写成完成。** 剩余：`interp_exec`（2,300 行）、
`lower_expr`（2,296）、`generics`（2,167）、`parse_grammar`（2,109）、
`resolver`（2,058）五个 >2,000 行模块（checkrepo 过渡额度：`lower_expr`/
`interp_exec` 2,300、`parse_grammar`/`generics` 2,200、`resolver` 2,100）；
其中强连通簇需先重构调用形状；共享 VM/表/全局状态重；import/pub 仍是
词法级近似；`VM`/`Ctx`/`LG` 字段全 `pub`，无 `pub(package)`；typed `llvm_sys`
第一切片已落，但 `llvm_shim` 内部 int 句柄表/状态块、`abi_bridge.vel` 与
`vela_mem_*` int 地址仍是剩余内部 int 桥；无模块级增量/并行编译（构建/测试
内容哈希缓存 `f777fa3` 已合入，但不是模块级增量编译）；std/tools 包化与
根 workspace 未做。

`6590f11` 实测事实（除脚本源码、缓存性能与 `vela-pkg.exe` 外沿用 `92714b4` 实测）：

| 事实 | 值 |
|---|---|
| C/C++ 跟踪文件 | **0**；`runtime/` 已删除；C 运行时导出 **0**；ignored 0 |
| LLVM-C 桥 | 独立叶子包 `compiler/pkgs/llvm_sys`（零依赖）：12 个 opaque 句柄空 struct + **129 个私有 LLVM-C `unsafe extern c def`**（LLVM 23.1.1 头文件逐项核对；旧 130/123 计数有误；size 档为 `iroutliner` 新增 `LLVMGetFirstFunction`/`LLVMGetNextFunction`/`LLVMCountBasicBlocks`/`LLVMGetValueName2`，由 125 增至 129）+ 129 个 typed `pub unsafe def llvm_c_*` 包装（句柄/指针/C 字符串/out 参数全部 typed：`*mut T`/`*const T`/`*const u8`/`*mut u8`/`*mut *mut T`）；7 个 `vela_*` 原始内存 helper 在 `llvm_sys/src/vela_mem.vel`（`vela_mem_*`，仍 int 地址）。`compiler/pkgs/llvm_shim`（依赖 `llvm_sys`）：`llvm_shim.vel` + `shim_helpers.vel` 是 92 个 `unsafe def vshim_*`（87 个 `pub`）；`abi_bridge.vel` 是内部 int 句柄/状态块 ↔ typed 句柄的唯一转换层（`ptr_from_int`/`ptr_to_int` 仅此文件；`sh_llvm_c_*` 129 个一调用转发）；driver 单个私有 `_exit` extern；`llvm_backend` 不依赖 `llvm_sys`。**剩余 FFI 债**：`llvm_shim` 内部 int handle 表/状态块、`abi_bridge.vel`、7 个 `vela_mem_*` int 地址、`std.sys` 的 47 个 extern 仍是 x64 int 指针 ABI（I-06/I-07 完整项未完成） |
| 编译器结构 | `compiler/vela.pkg` workspace：**9 包、40 个库模块**（42 个 `.vel` 含 2 个 bin；约 45.5k 行）；真实 file=module、默认私有 + 显式 `pub`、`from ... import ...`；包级 DAG 无环（`core`/`lexer`/`llvm_sys` 为叶子，`llvm_backend` 只依赖 `core`+`llvm_shim`，`llvm_shim` 依赖 `llvm_sys`，仅 `driver` 依赖全部阶段）；`compiler/vela.lock` 已提交（9 包）；`tools/link-compiler.vel` 与 `build/compiler.vel` 已删除；import/pub 仍由标识符出现生成（过宽）；非 `pub` 的 `unsafe extern c def` 在多文件程序中按模块私有（`name$<file>`，后端发符号时擦除后缀） |
| 构建/测试/检查工具 | Vela：`tools/build.vel` **815 行/30,072 B**（原 1,628 行/59,524 B；含内容哈希构建/测试缓存）、`tools/check-repository.vel` 254 行/10,488 B（原 524 行/18,127 B；含模块行数棘轮）、`tests/run_tests.vel` 406 行/15,167 B（原 994 行/36,359 B）、`tools/vela-pkg.vel` 1,242 行/44,007 B（原 2,490 行/89,666 B）；四项合计 **2,717 行/99,734 B**（原 5,636 行/203,676 B；保留 48.2% 行/49.0% 字节）。**脚本源码已减半**（`88165cd`/`6590f11` 已合入；**不是代码量减半**：纯代码行 4,744→2,698 −43.1%，注释 572→19、空行 320→0、2 空格缩进）；小工具减半仍受静态 CRT 地板限制 |
| 剩余 PowerShell | 4 个必需脚本加 1 个可选下载器：`tools/build.ps1` 58 行（stage0 启动器）、`tools/seed.ps1` 38 行（gzip 编解码）、`tests/run.ps1` 26 行、`tools/check-repository.ps1` 42 行；可选 `tools/fetch-llvm.ps1` 193 行 |
| 工具链边界 | 构建/链接路径没有 `cl.exe`/`vcvars`；MSVC/UCRT 库目录（`libcmt.lib` 等）仍是链接输入；`benches/run_bench.vel` 仍自带 `find_vcvars`（不在构建路径） |
| 外部 ABI | LLVM 23.1.1（`LLVM-C.dll`、`LLVM-C.lib`、`lld-link`、头文件）与 Windows x64 ABI 仍是外部依赖；`library/std/src` 的 **47 个 `unsafe extern c def`**（mem 15、net 18、sync 9、thread 3、fs 2）全部在 `sys/windows.vel`，业务模块 0 extern；`std.sys` 是 typed PAL 门面（仍是 std 模块，不是独立 `vela.pkg`，Windows-only，能力仍是词法 `unsafe` + 人工契约）；safety-api 后 `std.mem` 的裸地址入口全部是 `unsafe def`，`std.bytes` 裸访问是 `unsafe def`、`Buffer` 为 move-only；`std.sync` 的 `Channel` 是不透明 typed handle（私有 raw、无安全 codec），`Mutex`/`Condvar` 仍是 Copy typed handle 但其 codec 为 `unsafe def`；`std.thread` 仍只有 `(int) -> None` 单字入口、`join` 为 `unsafe def`、typed handle 不能安全跨线程（task-38） |
| IR 不动点 | **54,736,467 bytes identical**（size 档树全量构建实测，比较两代默认 O2 IR；`92714b4` 起为该值，脚本重构 `88165cd`/`6590f11` 后仍一致；历史：`c79dbc7` 54,242,435、llvm-abi 52,067,667、2d84e00 51,378,068） |
| 完整测试 | **570 passed / 0 failed**（570 checks，1,010 captures，含 `selfhost_fixpoint`；引用用例 11 run + 42 refuse）；真实全量两次均为 570/0（1,010 captures） |
| Seed | `compiler/bootstrap/vela-seed.exe.gz`：**1,767,303 字节**，SHA-256 `DE0CFCD8C6CCA5795E78EEC64481C617B48C74407267211E2D5F3FD21D217D4D`；解压 `build/vela.exe`：**4,976,128 字节**，SHA-256 `D2DDA0D37EBD3BACDAA2E45DDFD20D692F87B934FE41CDEC17DB76A2627E57E5`；由已验证 stage2 经 canonical codec 重打包，inflate/repack 往返哈希一致、稳态重生成可复现；唯一 tracked 二进制，仍是预编译 stage0。历史：`c79dbc7` seed 2,693,851 字节/解压 8,334,848 字节；size 前 seed 2,719,827 字节/解压 8,412,672 字节 |
| Size 档 | `VELA_SIZE_OPT=oz\|os\|off`（默认 `oz`）：compiler.exe/vela.exe 8,412,672→**4,976,128 B（−40.85%，59.15%）**；seed gz 2,719,827→**1,767,303 B（−35.03%，64.97%）**；build.exe 217,600→195,584（−10.1%）；vela-pkg.exe 586,752→**345,600 B**（−41.1%；脚本减半使 size 档产物由 418,816 进一步降到 345,600，其余工具二进制不变）；check-repository.exe 180,224→172,544（−4.3%）；run_tests.exe 209,408→191,488（−8.6%）；vela-lexer.exe 270,848 未变。**二进制未达减半**。构建耗时代价：稳态完整构建约 **428s**（过渡约 498s；原 O2 约 276s；自编译 size 档 262–311s vs O2 63–86s，主要花在两遍 `iroutliner`）；`-Dev` 88s |
| 构建/测试缓存 | 仅 Vela 实现（`tools/build.vel`，`build/cache`，64 位 FNV 双哈希内容键，键含 `VELA_NO_OPT`/`VELA_STD`/`VELA_SELF`/`VELA_SIZE_OPT` 档等；失败不缓存；`-Filter`/`-UpdateDigests` 永远真跑；`VELA_NO_CACHE=1` 绕过）。热实测（`team/scripts-core` 分支，脚本重构后）：`build\build.exe -Quiet` **0.78–1.1s**、热全量测试 **1.0s**；经未改 PowerShell stage0 `tools\build.ps1 -Quiet` 热全量构建 **3.3s**（**未达 100×/2.5s**）。此前 `92714b4` 实测（`build.exe` 0.548–0.611s 中位 0.56s、`build.exe -TestOnly -Shards 6 -Quiet` 0.71–0.80s 中位 0.76s、`tests\run.ps1 -Quiet -Shards 6` 中位 1.10s、stage0 2.79–4.13s 中位 3.1–3.6s 约 80–95×）为历史 |
| 目录布局 | Rust 风格结构：仓库 `benches/`（由 `benchmarks/` 改名）、`compiler/`、`library/std/src/`、`examples/`、`tests/`、`tools/`、`docs/`；`vela new` 脚手架为 `src/`、`tests/`、`examples/`、`benches/`；Vela 保留自有包管理器（`vela-pkg`、`vela.pkg`、`vela.lock`、`[dependency.<name>]`）；workspace fixture 仍用 `packages/`（由 `members` 显式列出） |
| 基准 | `benches/` 只有 Vela 基准源与 `benches/results/` 历史原始结果；C++ 对照源与旧 benchmark `.ps1` 此前已删除 |
| 仓库门禁 | `checkrepo` ok；**1,281 tracked files**；C/C++ 跟踪文件 0；ignored 0 |

仍未清除、也不隐藏的剩余债：

- **FFI 设计**：typed `llvm_sys` 第一切片已落（129 LLVM-C extern 全部 typed、
  独立包、模块私有 extern、C 原型命名/符号恢复），但 `llvm_shim` 内部 int
  handle 表/状态块与 `abi_bridge.vel` 转换层、7 个 `vela_mem_*` int 地址、
  driver 的 `_exit`、`size_t` 等 x64 int、无所有权/生命周期句柄类型、无 32 位/
  非 Windows，仍是 I-06/I-07 未完成的 FFI 债，不是成熟 FFI/OS 设计。std 的
  47 个 extern 已收口到 `std.sys`/`sys/windows.vel`，但 `std.sys` 仍是 std 模块、
  平台仍只有 Windows、能力仍是词法 `unsafe`。
- **完整内存/安全引用模型（task-25，in_progress，第一/第二切片已合入但远未完整）**：
  安全引用第一切片（`c79dbc7`）与第二切片（`de21926`）已合入（`&T`/`&mut T`、
  `&place`、`*r` 读/写、保守词法借用检查、返回引用+单输入生命周期省略、
  `&*r`/`&mut *r` 重借用、`*r += v`、通过引用调方法、解释器/LLVM 双路径一致；
  11 run + 42 refuse）；typed raw pointers 已补齐全 pointee（ptr-model）。仍缺：
  NLL/最后使用分析、显式生命周期参数（`'a`）、多输入引用消歧、引用字段/struct/
  enum/数组/闭包/全局聚合、方法返回引用、引用与 raw pointer/FFI 转换、
  Send/Sync/async 引用、`Drop`/部分移动、provenance/边界/UB 检测、数组/`str`/
  `bytes` 切片视图（只有 `str` 的 `s[a:b]`/`s[a:]`）；借用是根绑定粒度
  （`&mut s.a` 与 `&s.b` 冲突）。安全引用仍保守，不可宣称比 Rust 安全；
  task-25 完成前不得声称内存安全或生产成熟。
- **并发（task-38，未完成）**：safety-api 后 `Channel` 为不透明 typed handle、
  裸访问/codec/free/unlock/wait/join/shutdown 已标 `unsafe def`，安全代码不能
  直接触达裸地址或伪造句柄；但 `Mutex`/`Condvar`/`Channel`/`Thread` 仍是 Copy
  值、无 RAII/Drop/guard 与所有权/生命周期、无 `Mutex<T>`+poisoning、无
  Send/Sync、无泛型 `Sender[T]`/`Receiver[T]`、`std.thread` 仍只有
  `(int) -> None` 单字入口、无 typed thread spawn、无 M:N；unsafe 内部仍无
  运行期边界/悬垂/double-free/数据竞争检查。
- **内存行为与 stdlib 审计（task-39，第一切片完成，其余开放）**：encoding/str/
  path 线性化已落地（8 KiB encoding 651.2 MB/385ms → 2.68 MB/17ms；新 100 KiB
  42ms/8.5MB；旧 base64 100 KiB 理论 8.89GB）；仍开放 runtime `ll_concat_into`
  malloc 不释放/arena 回收、std 其他 O(n log n) 复制、分配统计/上限/OOM、
  compiler 内部拼接热点。
- **语言设计基线（task-40，已完成 `7a21b21`）**：11 域 241 条机制、P0 42/P1 140/
  P2 59、19 个提案；宏/注解/cfg/const eval/`import *`/re-export/分组导入/
  `pub(crate)`/模块接口/prelude/完整 trait/切片等仍是结构性空白，基线不是实现。
- **构建/测试提速（task-19，进行中）**：`-Dev` 单代开发快路径（seed 解压 →
  构建包工具 → check 编译器 workspace → 一次自编译 → 晋升 `build/vela.exe`，
  跳过 stage2 IR/fixpoint/seed 重打包/包构建冒烟；size 档实测 163s → 88s，
  O2 时 82s、97s 与热机 56s 为历史，随条件变化；**不是验收门禁**，验收仍须
  完整 build+fixpoint+seed+测试）；`VELA_NO_OPT=1` 配 `-Dev`/`-TestOnly` 跳过
  O2（仅 dev；未优化编译器解析大型源会栈溢出，不能用于验收）；`-Shards N`
  并行测试（6 shards 全量 570/0 冷约 136–181s；串行约 496s/500s 为历史）。
  **纯 Vela 的内容哈希构建/测试缓存已合入**（`f777fa3`）：热实测
  （`team/scripts-core` 分支，脚本重构后）`build\build.exe -Quiet`
  **0.78–1.1s**、热全量测试 **1.0s**；经未改 PowerShell stage0
  `tools\build.ps1 -Quiet` 热全量 **3.3s**（**未达 100×/2.5s**，瓶颈=inflate
  seed 0.46s + 用 seed 重编译 `build.vel` 约 1.5–2s + 缓存命中约 0.8–1.1s + PS
  启动/复制 DLL；此前 `92714b4` 的 0.56s/0.76s/1.10s 与 2.79–4.13s 约 80–95×
  为历史）。**已合入**：脚本源码减半（`88165cd`/`6590f11`，四项合计 5,636 行/
  203,676 B → 2,717 行/99,734 B，保留 48.2% 行/49.0% 字节；纯代码行
  4,744→2,698 −43.1%，注释 572→19，空行 320→0，2 空格缩进）。**未完成/未做**：
  小工具减半（静态 CRT 地板）、增量模块/前端缓存、并行 lowering/构建、冷构建
  耗时（size 档完整稳态约 428s）；对比 rustc 100× 目标未测未达。**size 档已
  合入但未达减半**（compiler 4,976,128 B，−40.85%；seed 1,767,303 B，−35.03%；
  vela-pkg.exe 345,600 B）。
- **task-15 backlog**：内建清理、错误/诊断统一、语法补全。
- **编译器架构（task-36，in_progress）**：5 个 >2k 行模块与强连通簇、共享
  VM/表/全局状态、import/pub 词法近似、`VM`/`Ctx`/`LG` 字段全 `pub`、无
  `pub(package)`、`llvm_shim` 内部 int 句柄表/状态块、std/tools 包化与根
  workspace、增量/并行编译未做。
- **PowerShell stage0**：构建/测试/检查逻辑已在 Vela，但干净检出仍需要
  `build.ps1`/`seed.ps1`/`run.ps1`/`check-repository.ps1`；`seed.ps1` 是规范
  gzip 编解码（Vela 尚无 gzip 原语）。`fetch-llvm.ps1` 为可选下载器。
- **MSVC/UCRT 库目录**仍是链接输入；`benches/run_bench.vel` 仍自带 `find_vcvars`
  （不在构建路径）。
- **预编译 seed stage0**：单一、文档化、可复现，但仍是冷启动用的预编译二进制。
- **跨平台 / ABI**：OS 层与 LLVM-C 桥仍是 Windows x64 only。
- **P2 语言/运行时缺口**：async 方法、async lambda、Send/Sync、M:N 调度、
  标准库广度、跨平台、性能与编译速度测量。
- **硬指标仍未达成/未认证**：易用对齐 Python、安全比 Rust 更强、运行时比 C++
  更快、构建比 rustc 快 100×、高并发低延迟低内存均未达成；完全自举的严格边界
  （LLVM-C/OS ABI、预编译 seed stage0、PowerShell stage0/gzip、MSVC/UCRT 库）
  仍存在，不得写成全部清除。

当前工作顺序（2026-12-30）：

- **已完成/合入**：P0/P1（task-32/33/34/35）、task-37（`765ebc9`）、task-36
  Phase 1–3b（`592cf6a`、`2d84e00`）、llvm-abi（`eba68d9`）、ptr-model
  （`c4d0c86`）、task-40 语言设计基线（`7a21b21`）、task-39 第一切片
  （`2581dd1`）、safety-api 第一切片（`7ea5821`）、safe-refs 第一切片
  （`c79dbc7`）、task-19 的 `-Dev`/`VELA_NO_OPT`/`-Shards N`、safe-refs 第二
  切片（`de21926`）、内容哈希构建/测试缓存（`f777fa3`）、工具链 size 档
  （`01d8e3f`，`74d2b61`/`37a996e`/`92714b4`），以及脚本源码减半（`88165cd`
  合并 `team/scripts-core`、`6590f11` 合并 `team/scripts-pkg`）。
- **下一步，按序**：task-36 剩余（大模块/SCC、共享状态、可见性、内部 int 桥、
  std/tools 包化与根 workspace）→ task-25 完整内存/安全引用模型（NLL/显式
  生命周期/多输入消歧/引用字段/聚合/闭包/全局/方法返回引用/Drop/部分移动/
  provenance/边界/切片视图等；第一、第二切片已合入但远未完整）→ task-38
  `std.sync`/`std.thread` 重做（RAII/Drop/guard、`Mutex<T>`+poisoning、
  Send/Sync、泛型通道、typed thread spawn、M:N）→ task-39 剩余（runtime
  concat/arena、其他线性化、分配统计/上限/OOM、compiler 内部拼接热点）→
  task-19 剩余（小工具静态 CRT 地板、冷构建耗时、增量模块/前端
  缓存与并行 lowering；100× rustc 未测未达）→ task-15 内建/诊断/语法 backlog。
- **持续进行**：task-36 仍 **in_progress**；task-25 仍 **in_progress**；其余按
  lead 排期推进。不得把任何未完成项写成完成。

## 1. 用户目标

| 目标 | 含义 | 当前状态 |
|---|---|---|
| 对齐 Python 的便捷上手性 | 语法简单、可读、熟悉：`async/await`、字符串插值与拼接、`print`、`for`、import、解构，少仪式感；新特性不要求理解编译器内部。 | 设计约束，不是基准。保留便捷表面，重构实现。 |
| 运行时快于 C++ | 在声明的工作负载、机器和优化级别上，Vela 原生代码快于等价的 C++ 程序；打平、落后和方差都报告。 | **2026-12-25（`c373a46`）已测量，不作领先声明。** 启用 LLVM `default<O2>` 后，matmul 比其 `691819c` 自身快约 2.08×，但仍比 MSVC `/O2` C++ 串行慢约 15%；sieve 与未检查的 C++ 持平。C++ 对照源此前已删除；对当前树作任何结论前必须重新做同口径对照测量。原始数据与限制：[基线](PERFORMANCE_SAFETY_BASELINE.md) 与 `benches/results/`。 |
| 安全性至少对齐 Rust | 安全 Vela 无内存不安全、无静默 UB：索引/溢出/转换检查、安全代码无 null 与裸地址、无 use-after-free、FFI 受审计。 | **目标，尚未认证。** 边界/溢出/收窄测试通过，ownership/move 切片与安全引用第一、第二切片已合并（第一切片 `c79dbc7`：`&T`/`&mut T`、保守词法借用检查；第二切片 `de21926`：返回引用+单输入生命周期省略、`&*r`/`&mut *r` 重借用、`*r += v`、通过引用调方法；11 run + 42 refuse、解释器/LLVM 双路径一致）；但 NLL/生命周期标注、多输入引用消歧、引用字段/数组/闭包/全局聚合、方法返回引用、`Drop`/部分移动仍缺（task-25 仍 in_progress，未完成）；typed raw pointers 已全 pointee 但无 provenance，越界/悬垂/双重释放仍是 UB 且未检测；`std.mem` 裸地址入口已改为 `unsafe def`（安全代码不能调用），但 unsafe 内部无边界检查；数组/`str`/`bytes` 切片视图缺失（只有 `str` 的 `s[a:b]`/`s[a:]`）；`std.sync` 的 `Channel` 已是 typed handle、codec/free/unlock/wait/join 为 `unsafe def`，但 `Mutex`/`Condvar` 仍是 Copy typed handle、无 RAII/Drop/Send/Sync/poisoning（task-38 未完成）；`std.thread` 仍只有 `(int) -> None` 单字入口。安全引用模型仍保守，**不可宣称比 Rust 安全**；task-25/38 完成前不得声称内存安全或生产成熟。实测限制见 [基线](PERFORMANCE_SAFETY_BASELINE.md)。 |
| 高并发、低延迟、低占用 | 大量异步任务/连接复用少量 OS 线程；p50/p99 尾延迟低，单任务与空闲内存占用小。 | **目标，尚未测量。** 当前 async 是单线程协作式 FIFO（类型化 Future/Promise、cancel、TaskGroup）；`std.thread` 有真实 OS 线程但仅 `(int) -> None` 单字入口、typed handle 不能安全跨线程；无 Send/Sync、M:N 调度，尾延迟/占用测量未完成（task-38）。 |
| 编译速度达到 Rust 的 100 倍 | 匹配的源码、工具链与工作负载上，Vela 编译墙钟时间比 rustc 少 100 倍。 | **进取目标，尚无同口径 rustc 基线，未测未达。** 已合入：仅 Vela 的内容哈希构建/测试缓存（`f777fa3`）与脚本源码减半（`88165cd`/`6590f11`）——热实测（`team/scripts-core` 分支，脚本重构后）`build\build.exe -Quiet` **0.78–1.1s**、热全量测试 **1.0s**；经未改 PowerShell stage0 `tools\build.ps1 -Quiet` 热全量 **3.3s**（**未达 100×/2.5s**，瓶颈=inflate seed 0.46s + 用 seed 重编译 `build.vel` 约 1.5–2s + 缓存命中约 0.8–1.1s + PS 启动/复制 DLL；未把逻辑塞进 PowerShell）。此前 `92714b4` 实测（`build.exe` 0.548–0.611s 中位 0.56s、`build.exe -TestOnly -Shards 6 -Quiet` 0.71–0.80s 中位 0.76s、`tests\run.ps1 -Quiet -Shards 6` 中位 1.10s、stage0 2.79–4.13s 中位 3.1–3.6s 约 80–95×）为历史。size 档已合入（默认 `oz`，用户程序仍默认 O2）但冷构建更慢（稳态约 428s，原 O2 约 276s）；`-Dev` 单代开发快路径（size 档实测 163s → 88s；**不是验收门禁**）；`VELA_NO_OPT=1` 配 `-Dev`/`-TestOnly` 跳过 O2（仅 dev，未优化产物不能验收）；`-Shards N` 并行测试（6 shards 全量 570/0 冷约 136–181s）；`-TestOnly -Fast -Filter` 定向 4.5–17.3s。**脚本源码已减半**（四项合计 5,636 行/203,676 B → 2,717 行/99,734 B，保留 48.2% 行/49.0% 字节；纯代码行 4,744→2,698 −43.1%，注释 572→19、空行 320→0、2 空格缩进）。**未完成**：小工具减半（静态 CRT 地板）、增量模块/前端缓存、并行 lowering/构建；实际差距更小就如实报告。 |

100× 不是口号。只有按下面协议可复现的结果才算数。

## 2. 测量协议

- **运行时**：记录 CPU、RAM、OS、LLVM 版本、优化级别、确切源码版本、输入、线程与
  设备；报告中位数/最好/最差。比较相同算法和相同检查语义，不能悄悄拿带检查
  Vela 对比未检查 C++。
- **并发/延迟/占用**：写清任务/连接数、限速；报告 p50/p95/p99 延迟、吞吐、峰值
  常驻内存、单任务内存、空闲占用、调度器/线程数；验证取消与关闭。
- **编译时间**：冷构建与热构建分开；记录编译器版本、参数、源码行数、前端和
  LLVM/LTO 耗时、确切命令。Rust 对比需编译等价工作并采用相同优化/输出目标。
- **安全性**：每条断言给出拒绝用例、期望诊断，并验证解释器与 LLVM 都执行该规则；
  显式 FFI 的不安全使用单独计数。
- 原始结果放在基准旁（`benches/results/`）或带日期的报告中；文档链接原始数据，
  不以散文代替测量。

## 3. 里程碑

### P0 — 完全自举收口（已完成，合并于 `6d0c60b`；以下为当时的历史基线，当前数据见第 0 节）

**按 [SELFHOST_CLOSURE.zh-CN.md](SELFHOST_CLOSURE.zh-CN.md) 的定义已达成：** 编译器、
运行期语义与标准库来自 Vela 源码或 Vela 编译器生成的代码；bootstrap/build/test/
check 逻辑在 Vela；没有 C/C++ 跟踪源；`runtime/` 已删除；LLVM-C 桥是手写 Vela；
唯一 tracked bootstrap 二进制有文档且可复现；PowerShell 缩为最小 stage0 启动器、
gzip 编解码和薄包装。这**不**意味着没有外部 ABI、没有 seed、没有脚本——剩余债
见第 0 节与 SELFHOST_CLOSURE。

已落地：

- **P0.1 LLVM-C shim → Vela（task-32，completed/merged `6dee340`）**：
  `runtime/vela_llvm_shim.c/.h`（3,925 行、102 声明）已删除，`runtime/` 目录与
  `tools/gen-shim-decls.ps1` 一并删除。`compiler/src/llvm_shim.vel`（3,562 行、
  131 个 `unsafe extern c def` LLVM-C 入口）承担桥接、句柄表、校验与缓冲。x64
  int 指针桥是诚实的 FFI 债。
- **P0.2 Vela-native bootstrap/build/test/check（task-33，completed/merged
  `6d0c60b`）**：`tools/build.vel`、`tools/check-repository.vel`、
  `tests/run_tests.vel` 承担构建、fixpoint、seed 重打包、测试与卫生检查逻辑。
  PowerShell 只剩 stage0/包装与 gzip 编解码（52/38/26/37 行）及可选
  `tools/fetch-llvm.ps1`（193 行）。构建/链接路径无 `cl.exe`/`vcvars`；
  MSVC/UCRT 库目录仍是链接输入。
- **P0.3 最小、可复现 seed（task-33，completed）**：唯一 tracked 二进制
  2,551,645 字节，SHA-256
  `307392C43F6502B34CC6A85C3417C8618E5FFE11FF6340F5CCDAFB7049012D16`；
  解压 7,907,328 字节，SHA-256
  `B34B2A14F39F4DB718824A1BFFA43FC9A6851BF95A452D1DD9400AB908E2F12A`。
  规范 gzip 编解码（`tools/seed.ps1`）、`/brepro` 链接与 `-RegenerateSeed` 记录在
  `compiler/bootstrap/README.md`。
- **P0.4 文档与门禁（task-35，completed）**：本路线图、SELFHOST_CLOSURE 与
  FEATURE_GAP_MATRIX 记录最终事实与剩余边界。

`6d0c60b` 的 P0 退出数据：C/C++ 跟踪文件 = 0；`runtime/` 已删除；C 运行时导出 = 0；
构建 fixpoint **51,019,172 bytes identical**；完整套件 **460 passed / 0 failed
（460 checks，868 captures）**；`checkrepo` ok，**1013 tracked files**；seed hash
已记录。剩余债（FFI 设计、PowerShell stage0 编解码、MSVC/UCRT 库目录、预编译 seed、
跨平台/LLVM-C ABI、编译器架构）见第 0 节与 SELFHOST_CLOSURE。

### P1 — Rust 风格项目/包目录结构（已完成，已合并）

**已达成（task-34，合并 `db1ea07`，最终 `6d0c60b`）：**

- 仓库顶层 `benchmarks/` 改名为 `benches/`；`benches/` 只含 Vela 基准源与
  `benches/results/`。
- `vela new` 脚手架生成标准 `src/`、`tests/`、`examples/`、`benches/` 目录；
  layout-dev 更新了包目标、夹具、manifest/golden 与路径引用，并同步了
  PACKAGES/README/ARCHITECTURE。
- Vela 保留自有包管理器与清单：`vela-pkg`、`vela.pkg`、`vela.lock`、
  `[dependency.<name>]`。这是目录结构对齐，不是克隆其他语言的包格式。workspace
  fixture 仍用 `packages/`（成员显式列出）。（历史：`6d0c60b` 时根仓库仍无
  `vela.pkg` 清单、编译器仍由 `tools/link-compiler.vel` 拼接；task-36 Phase 1/2
  已改为 `compiler/vela.pkg` workspace，llvm-abi 之后为 9 包、40 库模块，见第 0 节。）

### 已合入 — task-37、task-36 Phase 1–3b 与 2d84e00 之后的切片（task-36 整体仍 in_progress）

**状态：** task-37 于 `765ebc9` 合并；task-36 Phase 1/2/3a 于 `592cf6a`、Phase 3b
+ 检查器类型一致性修复 + vela-pkg 数组缓冲修正在 `2d84e00` 合并。此后
llvm-abi（`eba68d9`：typed `llvm_sys`、9 包 DAG、模块私有 raw extern）、
ptr-model（`c4d0c86`）、task-40（`7a21b21`）、task-39 第一切片（`2581dd1`）、
safety-api（`7ea5821`）、safe-refs 第一切片（`c79dbc7`）、task-19 的
  `-Dev`/`VELA_NO_OPT`/`-Shards N`、safe-refs 第二切片（`de21926`）、内容哈希
  构建/测试缓存（`f777fa3`）、工具链 size 档（`01d8e3f`，`74d2b61`/`37a996e`/
  `92714b4`）、脚本源码减半（`88165cd` 合并 `team/scripts-core`、`6590f11` 合并
  `team/scripts-pkg`）已合入。task-36 仍 **in_progress**，不得标为完成；当前剩余与下一步
见第 0 节，编译期证据见
[COMPILER_ARCHITECTURE.zh-CN.md](COMPILER_ARCHITECTURE.zh-CN.md)。

- **编译器架构已交付**：`compiler/pkgs` 下 9 包、40 库模块（42 个 `.vel` 含 2 个
  bin），真实 file=module/import/pub，包级 DAG 无环；`tools/link-compiler.vel` 与
  `build/compiler.vel` 已删除；包为 core、lexer、syntax、sema、interp、llvm_shim、
  **llvm_sys**、llvm_backend、driver；checkrepo 有 `compiler/pkgs` 布局门禁与
  模块行数棘轮。
- **仍开放**：`interp_exec`（2,300）、`lower_expr`（2,296）、`generics`（2,167）、
  `parse_grammar`（2,109）、`resolver`（2,058）五个 >2,000 行模块与强连通簇的
  调用形状重构；共享 VM/表/全局状态；import/pub 词法级近似；`VM`/`Ctx`/`LG`
  字段全 `pub`、无 `pub(package)`；std/tools 包化与根 workspace；增量/并行编译。
- **FFI/OS 边界**：typed `llvm_sys` 已落（12 opaque 句柄 + 129 私有 LLVM-C
  extern + 129 typed 包装；`vela_mem.vel` 7 个 `vela_*` helper；`abi_bridge.vel`
  为 shim 内部 int ↔ typed 的唯一转换层；driver 单个 `_exit`）；剩余 FFI 债是
  `llvm_shim` 内部 int 句柄表/状态块、`abi_bridge.vel`、7 个 `vela_mem_*` int
  地址、`size_t` 等 x64 int、无所有权/生命周期句柄类型、`std.sys` 的 47 个 extern
  x64 int 指针 ABI（I-06/I-07 完整项未完成）。std 的 47 个 extern 已收口到
  `std.sys`/`sys/windows.vel`，但 `std.sys` 仍是 std 模块、Windows-only、能力
  仍是词法 `unsafe` + 人工契约；safety-api 后 `std.mem` 裸地址与 `std.bytes`
  裸访问为 `unsafe def`、`Buffer` move-only、`Channel` typed handle、codec/free/
  unlock/wait/join/shutdown 为 `unsafe def`，但 `Mutex`/`Condvar`/`Channel`/
  `Thread` 仍无 RAII/Drop、Send/Sync、泛型通道、typed thread spawn（task-38）。
- **相关剩余债**：PowerShell stage0 包装与 gzip 编解码、MSVC/UCRT 库目录、预编译
  seed stage0、跨平台/LLVM-C ABI；在后续任务移除或重设计前保持开放。

### P2 — 语言、运行时、安全与证据（task-36 剩余与后续排期）

#### P2.1 语言 0.2 规范与前端

- **task-40（已完成，`7a21b21`）**：完整语言设计基线已产出（见
  [LANGUAGE_DESIGN_BASELINE.zh-CN.md](LANGUAGE_DESIGN_BASELINE.zh-CN.md)：11 域
  241 条机制、P0 42/P1 140/P2 59、19 个提案）；宏、注解、cfg、const eval、
  `import *`、re-export、分组导入、`pub(crate)`、模块接口、prelude、完整 trait、
  切片等仍是结构性空白，后续按基线实现并先写正反一致性用例。
- 把 [REDESIGN.zh-CN.md](REDESIGN.zh-CN.md) 变成可执行的语法、类型和运行时规则；
  实现前先写正反一致性用例，包含 Unicode 字符串索引/切片、f-string 格式错误、
  异步取消。
- 实现泛型/trait（泛型 enum/method、trait objects、默认方法、supertrait、关联
  类型）、模块/重新导出规则、`Result`/`Option`/`?`、字符串模型、类型化格式化与
  `Writer`、类型化 `Future[T]`/`Task[T]`。保留 `async/await`、字符串 `+`/`+=`、
  `f"..."`、`print`、`elif`、`pass`、解构和 `errdefer` 的便利，但通过共享
  trait/运行时接口实现，而不是编译器按类型分派的表。
- 内建清理、错误/诊断统一与语法补全（task-15）：把 print/math/string/array/io/env/
  process 原语迁到类型化 stdlib API；default/keyword/varargs/splat、推导式、
  装饰器/上下文管理器、字面量/运算符/切片表面、typed parallel-for/结构化迭代。

#### P2.2 安全与内存模型

- 推进 task-25（in_progress，第一、第二切片已合入 `c79dbc7`/`de21926`，远未
  完整）：已有 `&T`/`&mut T`、`&place`/`&mut place`、`*r` 读/写、函数参数引用、
  保守词法借用检查、`&T` Copy/`&mut T` move-only、解释器 `interp_ref.vel` +
  LLVM 双路径、返回引用+单输入生命周期省略、`&*r`/`&mut *r` 重借用、`*r += v`、
  通过引用调方法，11 run + 42 refuse；仍待 NLL/最后使用分析、显式生命周期参数
  （`'a`）、多输入引用消歧、引用字段/struct/enum/数组/闭包/全局聚合、方法返回
  引用、引用与 raw pointer/FFI 转换、Send/Sync/async 引用、`Drop`/部分移动、
  真正 non-null 引用、provenance/边界/UB 检测；借用是根绑定粒度（`&mut s.a` 与
  `&s.b` 冲突）；raw pointers（已全 pointee）不算安全引用。为数组/`str`/`bytes`
  增加切片视图（当前只有 `str` 的 `s[a:b]`/`s[a:]`）；`std.mem` 裸地址 API 已改为
  `unsafe def`，但仍是 unsafe 边界而非安全抽象。安全引用仍保守，不可宣称比
  Rust 安全。
- 加固 FFI 边界：capability 值/句柄及其生命周期、模块级策略、unsafe 方法、typed
  pointer ABI；减少安全代码中的 `mem`/`extern c` 逃逸口。

#### P2.3 Async 与并发

- 补齐 async 方法、`async lambda`、`Array[Future[T],N]`/嵌套 Future、取消超时/原因
  分类、task-local 取消、group 结果流、阻塞同步调用的取消检查点、长期运行记录
  回收/GC。
- task-38（未完成）：重做 `std.sync`/`std.thread`——RAII/Drop/guard、
  `Mutex<T>`+poisoning、静态 Send/Sync、泛型 `Sender[T]`/`Receiver[T]`、
  typed thread spawn、M:N；safety-api 已把 raw 地址/伪造句柄/误用 free 等入口
  改为 `unsafe def` 或私有字段拒绝，但 `Mutex`/`Condvar`/`Channel`/`Thread`
  仍是 Copy 值、无所有权/生命周期，codec 仍公开为 `unsafe def`，typed handle
  不能安全跨线程，unsafe 内部无运行期检查。
- 静态 Send/Sync 与类型化 M:N 运行时：取消、超时、任务组、通道、背压；测量低占用
  和尾延迟并验证取消/关闭。

#### P2.4 运行时与标准库

- Unicode `str`、拥有型 `String`/builder、类型化插值与格式化、`io.Writer`；
  `Result`/`?`；编译器和标准库先迁移。
- 成熟标准库：哈希 Map/Set/Deque/Heap、文件元数据/异步 IO、JSON/HTTP/TLS、时区、
  日志、测试框架、随机、压缩、统一错误模型；详见 STD_AUDIT、TEXT_FMT_IO、
  OWNED_TEXT_COLLECTIONS_FILEIO。
- task-39（第一切片已合入 `2581dd1`）：encoding/str/path 线性化（8 KiB encoding
  峰值 651.2 MB/385ms → 2.68 MB/17ms；新 100 KiB 42ms/8.5MB；旧 base64 100 KiB
  理论 8.89GB）；仍开放 runtime `ll_concat_into` malloc 不释放/arena 回收、std
  其他 O(n log n) 复制、分配统计/上限/OOM、compiler 内部拼接热点。

#### P2.5 跨平台

- 把 Windows-only OS ABI 用法（Win32/UCRT 细节）替换为面向 Windows/Linux/macOS 的
  可移植平台层；可移植的 build/test/check 工具与 CI；只保留隔离的、不可避免的
  OS ABI。跨平台 LLVM-C ABI 层也在此完成，不再按 Windows x64 int 指针契约编译。

#### P2.6 性能、编译速度与证据

- 按声明的工作负载、机器和优化级别对比 C++ 运行时基准；报告打平/落后/方差。C++
  对照源此前已删除；在 `benches/` 下恢复或补充匹配的对照程序后，才能对当前树
  下结论。
- 并发/吞吐/p99 延迟/内存占用基准。
- 编译耗时对比 rustc，拆分冷/热时间、编译器版本、参数、源码行数、前端和
  LLVM/LTO 耗时；补充阶段剖析和真实架构工作（task-19：`-Dev` 单代开发快路径已加
  ——size 档实测 163s → 88s，O2 时 82s、97s 与热机 56s 为历史，跳过 stage2 IR/
  fixpoint/seed 重打包/包构建冒烟，**不是验收门禁**；`VELA_NO_OPT=1` 配
  `-Dev`/`-TestOnly` 跳过 O2 仅限 dev（未优化编译器解析大型源会栈溢出，不能
  用于验收）；`-Shards N` 并行测试 6 shards 全量 570/0 冷约 136–181s；**仅 Vela
  的内容哈希构建/测试缓存已合入**（`f777fa3`）：热 `build\build.exe -Quiet`
  **0.78–1.1s**（`team/scripts-core` 分支，脚本重构后）、热全量测试 **1.0s**，
  经未改 PowerShell stage0 `tools\build.ps1 -Quiet` 热全量 **3.3s**（未达
  100×/2.5s；此前 92714b4 的 0.56s/0.76–1.10s 与 2.79–4.13s 为历史）；**size
  档已合入但未达减半、冷构建更慢**（完整稳态约 428s，原 O2 约 276s）；**脚本
  源码已减半**（`88165cd`/`6590f11`，四项合计 5,636 行/203,676 B → 2,717 行/
  99,734 B，保留 48.2% 行/49.0% 字节；纯代码行 4,744→2,698 −43.1%，注释
  572→19、空行 320→0、2 空格缩进；小工具减半仍受静态 CRT 地板限制）；增量
  模块/前端缓存、并行 lowering/构建、去重、更快的 IR 管线、缓存 stdlib/类型信息
  待做）。
  100× 是进取目标，未测未达；实际差距更小就如实报告。
- 新语义的安全拒绝语料，解释器与 LLVM 都验证；显式 unsafe FFI 单独计数。门槛
  通过前如实报告目标状态。

## 4. 非目标

- 为了让语言看起来精简而删除 Python 风格的便捷特性。
- 保留 0.1 原型语法或第二套 C 后端。
- 本仓库包含 IDE 插件/GUI。
- 用编译器内建或类型特判来冒充公共库行为。
- 用散文、挑选的小样本或未通过的测量门槛宣称速度/安全/自举达标。
- 用其他语言的清单格式替换 Vela 自有包管理器/清单；只借鉴目录结构约定。
- 把预编译 seed stage0、PowerShell stage0 包装/gzip 编解码、MSVC/UCRT 库目录、
  仍存在的内部 int 句柄桥（`llvm_shim` handle 表/状态块、`abi_bridge`、
  `vela_mem_*` int 地址、`std.sys` 的 x64 int 指针 ABI）当作已清除或成熟，
  直到它们被重设计。
- 在 task-25/task-38 完成前声称 Vela 比 Rust 安全、并发模型成熟或达到生产级；
  把 9 包 workspace 说成最终架构；把 `-Dev` 开发快路径当作验收门禁。
