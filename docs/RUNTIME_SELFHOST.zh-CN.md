# Vela 运行时自举审计

状态：**运行时 C 源与 LLVM-C shim C 源都已删除（仓库无 C 源）；仍不是“无预编译
seed / 无外部 ABI”的完整自举。** 编译器由 Vela 源码自编译，生成程序的运行期语义
（边界/算术/arena/IO/OS/rt/async）全部由 LLVM 后端的 `vl$*` internal helper 生成；
`runtime/vela_runtime.h` 与 `runtime/vela_llvm_runtime.c` 已删除，链接不再带 runtime
object。最后的 C 源 `runtime/vela_llvm_shim.c/.h` 也已删除，LLVM-C 绑定改由
`compiler/src/llvm_shim.vel` 的 Vela 实现承担：它用一块 `unsafe extern c def`
声明 LLVM-C 入口，不透明 handle 与 C 指针按 x86-64 ABI 以 `int` 传递，句柄表、
种类校验、错误消息和字节缓冲都在 Vela 里。剩下的外部依赖是 libLLVM（`LLVM-C.lib`
/ `LLVM-C.dll`）、UCRT/Win32 导入库、原生 bootstrap seed 与 PowerShell 构建入口。
以下按事实划边界，不把 LLVM-C 的外部 ABI 说成 Vela。

### 状态更新（main `6590f11`，2026-12-30；safe-refs 第二切片 + 缓存 + size 档 + 脚本源码减半）

- **当前编译器布局**：编译器是 `compiler/vela.pkg` 的 **9 包、40 个库模块**
  workspace（core、lexer、syntax、sema、interp、llvm_shim、**llvm_sys**、
  llvm_backend、driver；42 个 `.vel` 含 2 个 bin；`compiler/pkgs/<pkg>/src/*.vel`）；
  原 `compiler/src` 扁平/模块树已不存在。LLVM-C 桥是 `compiler/pkgs/llvm_sys`
  （叶子包：`llvm_sys.vel` **723 行**——12 个 opaque 句柄空 struct、**129** 个
  私有 LLVM-C `unsafe extern c def`、129 个 typed `pub unsafe def llvm_c_*`；
  llvm-abi 时 125，size 档为 `iroutliner` 新增 `LLVMGetFirstFunction`/
  `LLVMGetNextFunction`/`LLVMCountBasicBlocks`/`LLVMGetValueName2` 后为 129；
  `vela_mem.vel` 51 行——7 个 `vela_*` 原始内存 helper，仍 int 地址）与
  `compiler/pkgs/llvm_shim`（3 模块：`llvm_shim.vel` **1,866 行**、
  `shim_helpers.vel` **1,682 行**、`abi_bridge.vel` **581 行**；92 个
  `unsafe def vshim_*`，87 个 `pub`；`abi_bridge.vel` 是内部 int 句柄/状态块 ↔
  typed 句柄的唯一转换层，`sh_llvm_c_*` 129 个一调用转发；`llvm_c.vel` 已删除）；
  driver 另有 1 个私有 `_exit` extern。
- **当前运行时结论**：C/C++ 跟踪源 0、`runtime/` 删除、C 运行时导出 0；运行期
  语义（边界/算术/字符串/集合/错误/arena/IO/OS/rt/async 等）由 Vela 源码或
  Vela 编译器生成的 LLVM `vl$*` internal helper 承担；bootstrap seed 是 Vela
  编译器生成的原生二进制（**1,767,303 字节**，SHA-256 `DE0CFCD8...`，解压
  **4,976,128 字节**、SHA-256 `D2DDA0D3...`）。P0 完全自举收口已完成（当前
  `6590f11`：fixpoint **54,736,467 bytes**、完整测试 **570/0（1,010 captures）**、
  checkrepo ok **1,281 tracked files**）。**剩余非 Vela 边界不是“无”**：
  LLVM/OS ABI、预编译 seed、PowerShell stage0/gzip 编解码、MSVC/UCRT 库目录、
  Windows-only；FFI 设计仍不成熟（typed `llvm_sys` 第一切片已落，但
  `llvm_shim` 内部 int 句柄表/状态块、`abi_bridge.vel`、7 个 `vela_mem_*` int
  地址、`size_t` 等 x64 int、`std.sys` 47 个 extern 仍是 x64 int 指针 ABI；
  I-06/I-07 完整项未完成；std 47 个 extern 已由 task-37 收口到
  `std.sys`/`sys/windows.vel`，业务模块 0 extern，但 `std.sys` 仍是 std 模块、
  Windows-only、能力仍是词法 `unsafe` + 人工契约；safety-api 后 `std.mem` 裸
  地址入口/`std.bytes` 裸访问为 `unsafe def`、`Buffer` move-only、`Channel` 为
  不透明 typed handle）。task-25 完整内存/安全引用模型（in_progress，safe-refs
  第一、第二切片 `c79dbc7`/`de21926` 已合入但远未完整：已有返回引用+单输入生命
  周期省略、`&*r`/`&mut *r` 重借用、`*r += v`、通过引用调方法，11 run + 42 refuse；
  无 NLL/显式生命周期参数/引用字段聚合/切片/Drop/provenance）、task-38
  `std.sync`/`std.thread`、task-39 剩余（第一切片 `2581dd1` 已落 encoding/str/path
  线性化）、task-19（`-Dev`/`VELA_NO_OPT`/`-Shards N`、内容哈希构建/测试缓存
  `f777fa3`、size 档 `01d8e3f`、脚本源码减半 `88165cd`/`6590f11` 已加；热实测
  （`team/scripts-core` 分支）`build\build.exe -Quiet` 0.78–1.1s、热全量测试
  1.0s，经未改 PowerShell stage0 `tools\build.ps1 -Quiet` 热全量 3.3s，未达
  100×/2.5s；size 档二进制未达减半——compiler 4,976,128 B −40.85%、
  seed 1,767,303 B −35.03%、vela-pkg.exe 345,600 B，完整稳态构建约 428s；
  **脚本源码已减半**（四项 5,636 行/203,676 B → 2,717 行/99,734 B，48.2% 行/
  49.0% 字节；非代码量减半：纯代码行 4,744→2,698 −43.1%，注释 572→19、空行
  320→0、2 空格缩进）；小工具减半受静态 CRT 地板限制；无模块级增量编译/
  并行编译）仍开放；task-40 语言设计基线已完成（`7a21b21`：11 域 241 条
  机制、P0 42/P1 140/P2 59、19 个提案）。task-25 完成前不得声称内存安全、
  比 Rust 安全或生产成熟。严格口径见 [SELFHOST_CLOSURE.zh-CN.md](SELFHOST_CLOSURE.zh-CN.md)。
- 下文的历史迁移记录（`compiler/src` 路径、C 运行时行数、旧 seed/导出数）保留为
  当时证据；当前事实以上面和 SELFHOST_CLOSURE 为准。

## 现状：哪些是 Vela，哪些不是

| 组件 | 实现语言 | 实际职责 | 是否满足运行时自举 |
|---|---|---|---|
| `compiler/pkgs/*/src/*.vel`（9 包、40 个库模块） | Vela | 词法、语法、模块、检查器、LLVM IR 生成、驱动 | 是（编译器实现；真实 import/pub、无拼接；llvm_sys 为 typed LLVM-C 叶子包） |
| `library/std/src/*/mod.vel` | Vela | 可见 API 和库逻辑；`std.sys` 是安全 typed OS/PAL 门面，`std.sys.windows` 集中 47 个 `unsafe extern c def`（task-37） | 是（库逻辑 Vela）；仍经 `std.sys` 调用生成的 `vl$*` helper 与 Win32/UCRT 平台 ABI，不是“无平台 ABI”；`std.sys` 仍是 std 模块、Windows-only |
| `compiler/bootstrap/vela-seed.exe.gz` | 二进制（LLVM 后端从 Vela 源码生成的编译器可执行文件，gzip 压缩） | 冷启动引导种子 | 已不是 C 生成物；但仍是入库的预编译二进制种子，且依赖 `LLVM-C.dll`，不等于完整自举 |
| `runtime/vela_runtime.h` | **已删除** | 原 static 语义 helper 与 `vela_str` ABI；`vela_str` 两字段布局现只定义在 shim 头 | 不再存在 |
| `runtime/vela_llvm_runtime.c` | **已删除** | 原 46 行仅有注释的空占位；删除后 runtime object 彻底不再生成/链接 | 不再存在 |
| `runtime/` | **已删除（无 C 源）** | 原 `vela_llvm_shim.c/.h`（3925 行）已由 `compiler/pkgs/llvm_shim` 包取代 | 不再是 C 边界 |
| `compiler/pkgs/llvm_sys` + `compiler/pkgs/llvm_shim` | Vela（`llvm_sys/src/llvm_sys.vel`：12 个 opaque 句柄空 struct + 129 个私有 LLVM-C `unsafe extern c def`（llvm-abi 时 125）+ 129 个 typed `pub unsafe def llvm_c_*`；`vela_mem.vel`：7 个 `vela_*` 原始内存 helper；`llvm_shim`：`llvm_shim.vel` 1,866 + `shim_helpers.vel` 1,682 + `abi_bridge.vel` 581 行，92 个 `unsafe def vshim_*`，`abi_bridge.vel` 为内部 int 句柄/状态块 ↔ typed 句柄唯一转换层，`sh_llvm_c_*` 129 个一调用转发） | 句柄表、校验、错误缓冲、字节缓冲、target/context/module/IR builder 适配均在 Vela；typed `llvm_sys` 第一切片已落 | LLVM-C 的 FFI 边界在 Vela 源码里，语言语义（字符串/容器/错误/调度等）不在其中；外部 ABI 的入口仍是 libLLVM；`llvm_shim` 内部 int 句柄表/状态块、`abi_bridge.vel`、7 个 `vela_mem_*` int 地址、`size_t` 等 x64 int、无所有权/生命周期句柄类型仍是开放债（I-06/I-07 完整项未完成） |
| 系统库（UCRT、Windows API、`ws2_32` 等） | OS/C ABI | 内核/平台能力 | 任何原生语言都有这层外部边界，必须隔离，不算语言运行时实现 |

编译器自己生成的 LLVM IR 调用模块内 `vl$*` runtime helper，不再链接任何 `vela_*` 运行时符号。bootstrap seed 现在是
LLVM 后端从 Vela 编译器源码生成的原生可执行文件（原先 1.93MB 的生成 C 快照
`compiler/bootstrap/vela.c` 已删除，见下节）。所以“编译器是 Vela 写的、引导
不再是 C”是真的；**当前运行时语义也由 Vela 源码/编译器生成的 LLVM `vl$*`
helper 承担，C 运行时导出为 0（P0 完全自举收口已完成）**；但外部 LLVM/OS ABI、
预编译 seed、PowerShell stage0/gzip、MSVC/UCRT 库目录与 FFI 设计仍是开放边界，
不等于“无外部依赖”。（历史：把 Winsock 调用的实现继续加进
`runtime/vela_llvm_runtime.c` 是反方向，已停止并撤销；不会把那种实现提交为
“网络内置库”。）

## 最终边界

目标分层：

1. **Vela 源码/编译器生成的代码**：字符串、集合、错误、文本/格式化、内存管理策略、
   编码、路径、I/O 协议、网络协议状态机、并发调度策略和标准库逻辑。
2. **最小平台 ABI**：OS 系统调用/API、C 运行时的基础分配/文件/线程/套接字入口（如果
   编译器当前还不能直接调用系统调用），以及调用 LLVM-C 所需的 C ABI 声明。它只做
   “把参数交给 OS/LLVM”，不实现 concat、substr、字串格式化、容器、JSON、TCP 等
   语言/库语义。
3. **bootstrap seed**：只用于冷启动的已编译 Vela 编译器二进制（当前是 LLVM 后端
   构建、gzip 入库的 `vela-seed.exe.gz`），不是生产后端，也不是 C 生成物；最终
   验收要从独立且尽量小的 seed 重建新编译器，同时确认新编译出的运行时不再链接
   自研 C runtime。

“系统调用需要 OS”不是保留 C 语言实现标准库的理由。原生语言可以调用 ABI，但
语言语义不能长在另一个语言的 runtime 里。

## 迁移切片（必须实际消除，不是新目录）

0. **冻结边界**：禁止再往 C 运行时新增语言语义或标准库功能。网络先不实现，直到
   有 Vela 侧的运行时/ABI 方案；只做审计、测试与 Vela 源码的原型不冒充已交付。
1. **符号分类**：把 `runtime` 中每个导出符号分成“语言语义（要迁）”和
   “最小平台操作（保留）”。字符串/区域/数组/格式化/错误/扩展 IO 属于前者；
   OS 调用和 LLVM-C 调用属于后者。此表完成前不改名糊弄。
2. **可导出的 Vela 运行时模块**：语言需要提供明确的导出符号/ABI 声明，使 Vela
   写出的运行时函数能被编译器生成的 LLVM IR 直接按约定调用；同时补足稳定的低层
   内存/指针原语。不能把导出实现藏回 C。
3. **先迁字符串和内存**：`concat`、`substr`、字节访问、整数/布尔文本、区域与
   builder 是编译器和所有库的公共基础。迁移后必须让编译器自身链接 Vela runtime，
   重新做两代 IR 不动点；旧的 C runtime 可以只留 bootstrap 临时链接。
4. **迁错误、IO、线程、异步**：统一错误类型和取消/资源释放，清理 C 头里的语言
   语义实现；保留的 C 文件只剩最小平台 ABI 与 LLVM-C 声明。
5. **最后补标准库广度**：在 Vela runtime 之上实现 TCP/UDP/DNS/TLS/HTTP、容器、
   日期、随机/加密、压缩等。标准库成熟度清单见
   [STD_AUDIT.zh-CN.md](STD_AUDIT.zh-CN.md)。

第 0 步已经执行（撤销刚加的 C Winsock 包装）。第 1–5 步尚未完成；在完成之前，
任何“成熟标准库/完全自举”的说法都是不成立的。

## 验收标准

- 生产用 Vela 运行时/标准库的逻辑来源可追踪到 Vela 源码或被编译器生成的代码；
  仓库不再有实现语言语义的自研 C runtime 文件。
- C 侧剩余内容仅是最小 OS/LLVM-C ABI 绑定，并有边界测试与清单。
- 自编译产物（非仅 bootstrap seed）通过完整测试与 LLVM IR 不动点；编译器不依赖
  被删除的 C runtime 符号。
- 标准库的公开 API 使用统一错误、类型和资源语义；网络/文件/并发失败路径可区分，
  不用 bool/空串冒充结果。
- 审计文档中每一项都能指向代码和测试，不能用文档或空壳模块占位。

## 已推进的去 C 导出切片

- `runtime/vela_llvm_runtime.c` 已删除 `vela_llvm_bool_text` 导出。
  `to_str(bool)` 现在由 Vela 写的 LLVM 后端直接生成 `True`/`False` 分支与
  常量字符串（IR 中的 `.t1`/`.t2` 全局、普通 string-slot 构造），不再链接 C
  运行时的 bool 格式化符号。实测生成的样本 IR 中 `bool_text` 提及为 0，原生
  runtime 对象的符号表里也没有该定义。
- 为此只在 LLVM-C 薄 shim 中加了一个 `vshim_string_constant_buf(module,id)`
  加全局常量的 ABI 助手；它不实现 Vela 语义。`tools/gen-shim-decls.ps1` 已
  更新到 86 个声明并校验通过。
- bootstrap 的 C 头仍保留 `vela_bool_text` 供冷启动 seed 编译使用，这是 bootstrap
  临时路径，不是原生运行时的链接导出；生产 IR 已经不调用它。
- `vela_llvm_str_eq` 导出也已删除。字符串 `==`/`!=` 改由 Vela 后端生成：比较
  两个长度字段，长度一致才调用 UCRT 的 `memcmp` 比字节；结果的 `i1` 槽在入口块
  一次性预留（修正了循环内 alloca 导致独立 lexer 栈溢出的生成错误）。这仍使用
  不可避免的 C 库字节比较 ABI，但不再有语言运行时自己的比较符号。
- 同时删掉没有任何 LLVM 调用方或标准库调用方的 C 运行导出：
  `vela_llvm_str_empty`、`vela_llvm_str_len`、`vela_llvm_list_dir`。当前导出
  从 51 个降至 47 个；本轮增量构建的 IR 不动点为 3,894,654 字节一致，独立
  lexer 构建恢复成功，strings/fstring/to_str/concat/selfhost_fixpoint 过滤
  验证通过。
- `vela_llvm_abs_int`、`vela_llvm_shl_int`、`vela_llvm_shr_int` 导出也已删除。
  abs 由 Vela 后端生成符号选择 + INT64_MIN 检查；移位生成 0..63 计数检查、
  mask 后的 LLVM shl/ashr 和无效计数分支，并用常量错误串与源码位置进入同一个
  通用 panic 入口。shim 只新增 LLVM 指令 builder 与 NUL 结尾常量字符串的 ABI
  助手。当前 C 导出从 47 个降至 44 个；本轮构建 IR 不动点 3,913,841 字节一致，
  builtin_numeric/float_and_math/bitwise_ops/arith_basics/selfhost_fixpoint
  过滤通过。
- `vela_llvm_bytes_at`、`vela_llvm_str_at` 导出也已删除。字节读取生成通用
  `bounds_check` 调用 + GEP/load/zext；字符读取生成无符号越界分支、常量错误串
  的字符串 panic、以及合法时的现有 `substr` 调用。当前 C 导出从 44 个降至
  42 个，`vela_llvm_runtime.c` 缩到 468 行；本轮构建 IR 不动点 3,937,421 字节
  一致，builtin_str_low/strings/fstring_basic/str_index_out_of_range/
  selfhost_fixpoint 过滤通过。
- `vela_llvm_floor_div`、`vela_llvm_floor_mod` 导出也已删除。后端生成 sanitized
  divisor 的 `sdiv`/`srem` + floor 符号修正；除零与除法溢出分支发对应的精确
  panic 消息，取余的 INT64_MIN/-1 走安全 divisor 返回 0。C 导出从 42 个降至
  40 个，文件缩到 458 行；本轮构建 IR 不动点 3,966,847 字节一致，
  python_floor_semantics、zero_div_runtime、arith_basics、selfhost_fixpoint
  过滤通过。
- `vela_llvm_bounds_check`、`vela_llvm_fit_u8`、`vela_llvm_fit_i32` 导出也已删除。
  Vela 后端生成无符号边界/有符号窄化分支，失败时用 `int_text` + `concat` 在错误
  分支组装精确消息，再经 arena 复制成 NUL 结尾字节并交给通用 panic 入口；复制
  使用 `memcpy` 的 LLVM ABI 声明，不再有新的 C runtime 消息 helper。C 导出从
  40 个降至 37 个，运行文件缩到 443 行；构建 IR 不动点 6,384,234 字节一致，
  数组越界三种用例、`while_with_narrowing`、`literal_overflow`、
  `extern_u8_argument_out_of_range`、`selfhost_fixpoint` 过滤通过。
- `vela_llvm_add_range`、`vela_llvm_sub_range`、`vela_llvm_mul_range` 导出也已删除。
  Vela 后端生成 LLVM add/sub/mul、符号位溢出判断、除法回验乘法与 lo/hi 范围检查，
  失败走常量溢出 panic；同时修正了 `ll_for` 在求值起点/终点/步长后仍把分支写回
  旧基本块的生成缺陷（新内联 checked 表达式会生成控制流）。C 导出从 37 个降至
  34 个，`vela_llvm_runtime.c` 缩到 425 行；构建 IR 不动点 8,288,547 字节一致，
  int_overflow_add/int_overflow_mul/range_step/range_single_arg/arith_basics/
  selfhost_fixpoint 过滤通过。
- `vela_llvm_pow_int` 导出也已删除。Vela 后端生成二进制幂循环，result/base/exponent
  的槽位由新的 LLVM-C ABI 助手 `vshim_build_entry_alloca` 一次性放进函数入口块，
  避免循环内 alloca；每步使用已内联的 checked multiply，负指数与溢出 panic 走同
  一个常量消息入口。补充了之前未登记的 `**` 回归：`pow_operator`、`pow_negative`、
  `pow_overflow` 三条都通过（含解释器 panic 对照）。C 导出从 34 个降至 33 个，
  文件缩到 417 行；IR 不动点 8,305,369 字节一致。
- `vela_llvm_cstr` 导出也已删除。`extern c` 的 `str` 参数直接复用后端已有的
  `ll_cstr_copy`（arena 分配 + 字节复制 + 写入 NUL），只经过 arena/memcpy 原语；
  C 运行时从 417 行缩到 413 行。**计数更正**：此前用只匹配原始返回类型的正则
  统计导出，漏算了指针返回的 `vela_llvm_arena_alloc` 和 `vela_llvm_cstr`；本
  批移除 cstr 后实际导出是 34 个（不是沿用旧口径得到的 33）。构建 IR 不动点
  8,302,394 字节一致，extern_str（5）/extern_calls_as_declared/extern_c_probe
  （4）/selfhost_fixpoint 过滤通过。
- `vela_llvm_str_lit`、`vela_llvm_substr`、`vela_llvm_concat` 三个导出也已删除。
  Vela 后端直接写 `str` 槽字段：字面量/常量文本指向 LLVM 全局字节；切片按
  header 的 clamp 规则做零拷贝指针偏移；拼接用 UCRT `malloc` + 两段 `memcpy`
  + NUL 写入并填槽（零长度侧用新缓冲作 source，避免空指针复制）。没有新的
  C 运行时语义 helper。C 导出从 34 个降至 31 个，文件缩到 398 行；构建 IR
  不动点 16,430,299 字节一致。strings/builtin_str_low/fstring_basic/
  to_str_builtin/array_of_str/str_substr_bounds/extern_str/string_escapes/
  str_index_out_of_range/selfhost_fixpoint 过滤通过。
- `vela_llvm_int_text` 导出也已删除。Vela 后端生成十进制文本循环：入口块保存
  magnitude/accumulator，`sdiv/srem 10` 取数字，复用已内联的 `substr`/`concat`；
  `0` 与 `INT64_MIN` 走常量分支。C 导出从 31 个降至 30 个，文件缩到 393 行。
  这一步同时暴露并修复了两个已有 Vela 版格式化器的真实 `INT64_MIN` 溢出 bug：
  `interpreter.vel` 的 `ev_int_text`（`0 - v` panic）与 `checker.vel` 的
  `ck_int_text`（注释声称处理但代码没处理）。新增 `to_str_extremes` 并登记，
  覆盖 `INT64_MIN`/`INT64_MAX`/`-1`/大正数，编译+解释器通过；`to_str_builtin`、
  数组越界动态消息、`selfhost_fixpoint` 也通过。**待优化**：该 multi-block helper
  在每个调用点内联，使 IR 从 16,430,299 增到 40,278,926 字节（仍 fixpoint 一致，
  构建约 2 分钟）；后续应去重为单份生成函数，目前不把它说成成熟性能状态。
- 本轮完整验收：先跑完整 Fast 套件，**276 passed / 6 failed**；六个失败全是
  enum 数组用例构建报 `a tag comparison: the current block already ends with a
  terminator`。根因是 `ll_match` 在求值 match subject（例如 `b[0]`）前缓存
  `here`，而边界/内联检查现在会生成控制流，subject 求值后旧块已终止还往旧块
  追加 tag 比较；将 `here = lg.cur` 移到 subject 与 tag 加载之后，与之前
  `ll_for` 的修复同类。六个 enum 用例复测通过后重跑完整 Fast 套件：
  **282 passed / 0 failed（283 checks，Fast 只 skip selfhost_fixpoint）**；
  随后单独跑 `selfhost_fixpoint` 通过（第 2 代 IR 逐字节一致）。digests 按新的
  `interpreter.vel`/`checker.vel` 源内容更新了 lexer/parser 锁。
- `vela_llvm_unescape` 导出也已删除。Vela 后端生成完整转义字节循环：入口槽保存
  input/output 游标、hex 值/位数/limit；简单转义用顺序 select 链，`\x`/`\u` 共
  享最多 2/4 位的 hex 循环，`\u` 按原 header 的 `<0x80`/`<0x800`/其余写
  1/2/3 字节（保持原实现，不额外改变代理码点语义）。内存来自 UCRT malloc，
  结果写回 str 槽。构建暴露了两个真实问题并修掉：① A–F 十六进制值错误地减了
  字符起点 65/97 而非 55/87，导致 stage2 编译器用新 unescape 解出的 256 字节
  表在 A–F 组错位；② 把多个会发射 IR 的 builder 调用嵌套在参数里，C-bootstrap
  与 LLVM 后端按不同顺序求值，造成 fixpoint 指令顺序差；已把 hex 比较、简单转义
  select、2/3 字节 prefix/shift 组合全部拆成顺序局部变量。旧 `old-emitter.exe`
  被失败构建清掉后，用 `build/compile-old-emitter.bat` 从 `original-seed.c` 恢复
  再生成 seed。最终 IR fixpoint **40,497,066 字节一致**；C 运行时 390 行、29 个
  导出。新增 `unescape_runtime`（24 行输出）覆盖简单转义、未知/尾随、`\x` 部分
  与 0 位、`\u` ASCII/欧元/中文/代理码点/部分与 0 位、双反斜杠；官方 runner
  编译+解释器通过。完整 Fast：**284 passed / 0 failed（285 checks）**，只按设计
  skip `selfhost_fixpoint`（同一构建另行单跑通过）；`build/compiler.vel` 变化后
  用 `-UpdateDigests` 刷新了 `vm` 的 lexer/parser 摘要。
- 标准库网络起步：新增纯 Vela `library/std/src/net/mod.vel`，只用 `extern c` 直接声明
  Winsock ABI（`ws2_32`），没有新增 C socket wrapper，也没有新增
  `vela_llvm_*` 导出（仍 29 个）。`startup()` 把 WSAData 内存块作为显式
  context 返回，`shutdown(ctx)` 负责 WSACleanup/释放；实现数值 IPv4 的
  tcp_listen/tcp_connect/tcp_accept/local_port/send_text/recv_text/
  close_socket/last_error，错误用不同 Result 枚举的独立变体携带 Winsock 错误码。
  随后同一模块补 UDP：udp_bind/udp_send_to/udp_recv_from（返回数据文本、来源
  IPv4、来源端口，支持向来源回包与零长度数据报，不当成关闭）。socket 级
  `set_recv_timeout`/`set_send_timeout` 用 `setsockopt` 写 4 字节毫秒 DWORD
  （SO_RCVTIMEO=0x1006/SO_SNDTIMEO=0x1005，SOL_SOCKET=0xffff）；native
  `net_tcp_timeout` 验证没有数据时 recv 在 150ms 后返回 `RecvFailed(10060)`
  （WSAETIMEDOUT），且同一 socket 随后仍能收到 server 发来的 “after”。
  随后补主机名解析：`resolve_ipv4` 调 Winsock getaddrinfo（AF_INET /
  SOCK_STREAM / IPPROTO_TCP hints）只取第一个 IPv4 转成点分文本，
  `tcp_connect_host` 解析后连接；native `net_dns_local` 用 localhost 验证解析
  为 127.0.0.1 并连接到监听器成功；没有地址列表、服务解析或 IPv6。
  driver 只在 Windows 的 lld-link 参数里加 `ws2_32.lib`（import library 无引用
  即不导入）。同时修了 LLVM 后端的 `ll_fit`：i32→i32 等窄源赋值先
  `ll_wide(srck,v)` 成 i64 再做 U8/I32 范围比较，否则
  `err: i32 = WSAGetLastError()` 会报“比较两边类型不同”。新增 native
  `net_tcp_loopback` 完成同线程回环：绑定 127.0.0.1:0 → local_port →
  connect/accept → 双向 ping/pong → 非法地址失败 → 四个资源清理与 shutdown；
  新增 native `net_udp_loopback` 覆盖临时端口、ping/pong 来源地址回包、源端口
  匹配、零长度数据报与坏地址失败。上一轮完整 Fast：**287 passed / 0 failed（288 checks）**
  （Fast 仅 skip selfhost_fixpoint，同构建另行单跑通过）。本轮加入 net_dns_local
  与显式 std 导入命名空间后，按用户“快速开发”要求未等待全量重跑；定向回归
  net_ 4、encoding 2、module 18 通过，并执行 -UpdateDigests 刷新摘要。构建 IR
  fixpoint **40,501,762 字节一致**。
  网络仍明确局限：Windows-only、阻塞、以 IPv4 为主，解析只有 OS getaddrinfo
  的首个 IPv4；无地址列表/IPv6/非阻塞/连接超时/取消/
  TLS/HTTP，不是成熟网络库。
- **导入命名空间修正**：此前标准库目录是隐式搜索根，`import net` 与用户自己的
  `net.vel` 混在同一层，缺少归属。本轮修改 `module_path`：只有 `std.` 前缀
  才查标准库根（`VELA_STD` 或从根程序目录向上找到的 `library/std/src/`），裸名字
  只在导入者同目录查找。34 个文件（标准库模块、examples、tests）迁成
  `import std.xxx as xxx`，保留调用点 `xxx.foo()` 不变；ARCHITECTURE 同步。
  定向回归包括 module 18 项、encoding 2 项和 net_ 4 项，全部通过。
- **并发同步 Vela 化切片**：新增 `std.sync`，把互斥锁与条件变量句柄移到
  `std.thread` 之外的独立同步模块，并在 Vela 中实现有界多生产者/多消费者
  word 通道、谓词等待循环、关闭后排空和资源释放。C 侧只新增
  `vela_cond_new/free/wait/wake_one/wake_all` 五个 Win32 条件变量 ABI 适配
  符号（分别映射到 `InitializeConditionVariable`、`free`、`SleepConditionVariableCS`、
  `WakeConditionVariable`、`WakeAllConditionVariable`），没有在 C 中实现队列
  或调度策略。`examples/thread.vel` 已迁移到 `std.sync` 通道与 `std.thread`；新增
  `sync_condvar`、`sync_channel_mpmc`、`sync_channel_close` 三个原生线程测试，
  覆盖四等待者 `wake_all`、3×3 生产者/消费者 600 条消息、满队列阻塞发送者
  在 close 后全部唤醒并 join。详细语义、调用者义务和尚未完成的 Send/Sync/
  所有权隔离见 `CONCURRENCY_MODEL.zh-CN.md`。

- **interning 迁入 LLVM 生成码（同时合并）**：删除 C 运行时
  `vela_llvm_intern`/`vela_llvm_interned` 两个导出；LLVM 后端生成模块私有
  `@vela.intern.table`（8192 个 `str` 槽）和 `@vela.intern.count`，以及
  internal `vl$intern` 内容查找/追加 helper；`interned(h, file, line)` 在调用点
  做 unsigned 越界检查并直接加载表项，满 8192 条时 panic `string table full`。
  LLVM-C shim 增加 `vshim_global_zero`/`vshim_global_zero_buf`/
  `vshim_fn_set_internal` 三个生成原语；bootstrap C 由 old-emitter 重生成，
  仍走基线的 static intern，不是生产 LLVM 路径的运行时依赖。新增
  `intern_runtime`、`interned_out_of_range`、`intern_capacity_full` 测试。

- **整数/布尔/分隔符输出迁入 LLVM 生成码（本轮 task-12 切片）**：删除
  `runtime/vela_llvm_runtime.c` 的 `vela_llvm_emit_int`、`vela_llvm_emit_nl`、
  `vela_llvm_warn_int`、`vela_llvm_print_i64`、`vela_llvm_print_bool`、
  `vela_llvm_print_sep`、`vela_llvm_print_nl` 七个 C 导出。LLVM 后端为每个模块
  生成一份 internal `void @"vl$int_text"(ptr sret(%str), i64)`，统一供
  `to_str(int)`、`print(int)`、`emit_int`、`warn_int` 和 panic 行号使用（替换
  各调用点内联的整数格式化）；`to_str(bool)`/`print(bool)` 共用生成的
  `True`/`False` 分支；`print` 的分隔空格/换行以及 `emit_nl` 由后端常量字符串经
  `print_str`/`emit_str` 输出。当时 C 侧只剩 raw byte sink（`emit_str`/`warn_str`/
  `print_str`）、`warn_nl` 与浮点格式化（`print_f64`/`emit_float`）；这六个输出/
  警告导出已在下一节迁走。bootstrap
  seed 仍通过 `runtime/vela_runtime.h` 的 static `vela_print_*`/`vela_emit_*`/
  `vela_warn_*` 编译，这些 C 语义并未因导出删除而消失。移除后
  `vela_llvm_*` 导出从 25 降至 **18**；stage2 IR 中七个旧符号为 0，
  `vl$int_text` 仅有一份 `define internal`，本轮 fixpoint
  **58,183,655 字节一致**。定向 `to_str_extremes` 通过；临时 probe 覆盖
  `print` 多参数/布尔/`INT64_MIN`、`emit_int`/`emit_nl`、`warn_int` 的准确字节输出。
  最终完整套件 **326 passed / 0 failed**（326 checks，608 captures，包含
  `selfhost_fixpoint`）；本轮用 `tests/run.ps1 -UpdateDigests` 刷新了
  `lex vm` / `parse vm` 两个摘要锁。

- **字符串/浮点输出与警告路径迁入 LLVM 生成码（本轮 task-17 切片）**：删除
  `runtime/vela_llvm_runtime.c` 的 `vela_llvm_emit_str`、`vela_llvm_emit_float`、
  `vela_llvm_warn_str`、`vela_llvm_warn_nl`、`vela_llvm_print_f64`、
  `vela_llvm_print_str` 六个 C 导出。LLVM 后端为每个模块生成 internal
  `vl$write_stdout`/`vl$warn_text`/`vl$warn_newline`/`vl$write_float`，直接调用
  UCRT 的 `__acrt_iob_func`、`fwrite`、`fflush`、`fputc` 与变参 `printf`；
  `print`/`emit_str` 走 stdout helper，`warn_*` 保持 stdout flush、stderr 写入和
  stderr flush 的原顺序，`vl$write_float` 保留 `%.6f` 与单个 `nan` 拼写。
  LLVM-C shim 为此增加通用 `vshim_sig_vararg`（只把签名建成 variadic，并允许
  variadic 调用带固定实参以外的额外参数）；C 中没有新增格式语义。移除后
  `vela_llvm_*` 导出从 18 降至 **12**；stage2 IR 中旧六个输出符号为 0，四个
  helper 均为 `define internal`，`printf` 为 `declare i32 @printf(ptr, ...)`。
  合并 main 的 LLVM `default<O2>` 流水线后，本轮 fixpoint
  **28,201,547 字节一致**。注册并扩展现有
  `tests/cases/llvm/host_builtins`（覆盖 `emit_str`/`emit_int`/`emit_nl`/
  `emit_float`、NaN、`warn_*` 与 intern/unescape 路径；新增
  `tests/golden/host_builtins.out`），定向 `host_builtins` 与 `float_` 过滤通过。
  合并 main 后的最终完整套件 **353 passed / 0 failed**（353 checks，670 captures，包含
  `selfhost_fixpoint`）；本轮用 `tests/run.ps1 -UpdateDigests` 刷新了
  `lex vm` / `parse vm` 两个摘要锁。
  当时 bootstrap seed 仍通过 `runtime/vela_runtime.h` 的 static `vela_print_*`/
  `vela_emit_*`/`vela_warn_*` 编译；那个 C seed 与 old-emitter 路径在下面
  2026-12-26 的切片里已被原生二进制种子替换并删除。

## 编译器引导去 C 化：原生二进制种子替换 1.93MB 生成 C 快照（task-17 切片）

### 审计（改前）
- `compiler/bootstrap/vela.c`：1,932,946 字节、29,851 行 C11，sha256
  `A218A46069A5C228C4004E8976DF8810BE122B17338EB7899CB813CFF358EE42`。
  文件头自称 "Generated by the self-hosted Vela compiler. This file is a Vela
  program's meaning in C11."；内容是整套编译器的 C 翻译（`struct vl_Ctx` /
  `vl_VM` / `vl_LG` 与全部 vl_* 函数），`#include "vela_runtime.h"`。它由
  old-emitter（旧 C 后端编译器二进制，生成命令
  `old-emitter.exe emit-c build/compiler.vel > compiler/bootstrap/vela.c`；
  old-emitter.exe 不在仓库，只在 ignored `build/` 历史产物中出现）生成，只作
  bootstrap seed。
- 原 `tools/build.ps1` 的第二步用 MSVC `cl /std:c11 /O2` 编译这个 1.93MB C
  文件得到 `build/vela.exe`，再经由它构建 source linker、链接
  `build/compiler.vel` 并编译第 2 代。`cl.exe` 在引导与 runtime/shim 对象两处
  都必须存在。
- 即每个 fresh checkout 的第一次编译器引导依赖"旧 C 后端生成的整个编译器 C
  翻译 + MSVC 编译它"。这就是本轮要移除的 1.93MB C seed 与 old-emitter→C
  依赖。

### 本轮切片（已完成）
- 原生种子：`compiler/bootstrap/vela-seed.exe.gz`（最终入库 2,108,746 字节，
  SHA256 `A46E704A91100AB3073F2A5C8AF3DACA69D05E37B7E8091AC20A78332B0B6AB8`），
  解压为 6,355,968 字节的 Vela 编译器可执行文件 `build/vela.exe`。它由
  `tools/build.ps1 -RegenerateSeed` 从已通过 LLVM IR fixpoint 验证的第 2 代
  编译器（LLVM 后端从 Vela 源码 `build/compiler.vel` 生成）重新压缩写回；
  最初建立该资产时是同路径生成的 2,108,745 字节版本（SHA256 `94BD5DFC…`，
  其来源第 2 代 exe SHA256 `EEACAA80…`），`-RegenerateSeed` 验证并刷新后为
  当前值。它是唯一入库的 bootstrap 二进制资产，是真正的 Vela 编译器可执行
  文件，不是 C 生成物。
- 删除 `compiler/bootstrap/vela.c`（−1,932,946 字节 / −29,851 行）。仓库中不再
  存在生成的 C 编译器、`emit-c` 产物或 old-emitter 生成路径。
- `tools/build.ps1`：删除 `bootstrap compiler` 的 `cl` 步骤，改为把
  `compiler/bootstrap/vela-seed.exe.gz` 用 .NET GZipStream 解压到
  `build/vela.exe`（日志步骤 `inflate native bootstrap seed`）；其余阶段
  （`cl` 仅编 runtime/shim 对象、link-compiler、link compiler sources、
  check、self-compile、两代 IR fixpoint、提升 stage2、standalone lexer）不变。
  新增 `-RegenerateSeed`：在一次绿色构建（fixpoint 通过）后把验证过的第 2 代
  `build/vela.exe` 重新压缩写回 `compiler/bootstrap/vela-seed.exe.gz`，是刷新
  入库种子资产的唯一方式。
- `tools/check-repository.ps1`：显式把 `compiler/bootstrap/vela-seed.exe.gz` 列为
  唯一 tracked binary 例外（并要求该资产存在、仍受 MaxMB 大小上限约束）；
  `README.md` / `README.zh-CN.md` / `CONTRIBUTING.md` / `docs/ARCHITECTURE.md` /
  `docs/ARCHITECTURE.zh-CN.md` / `.gitattributes` 同步改写。

### 验证
- 从零构建验证（每次先删除整个 ignored `build/`，连同旧 C seed、
  old-emitter.exe、original-seed.c 等全部历史产物）：
  1. 初版原生种子（2,108,745 字节，SHA256 `94BD5DFC…`）→
     `tools/build.ps1`：C 编译步骤只有 `compile runtime`（`vela_llvm_shim.c`
     + `vela_llvm_runtime.c` 对象），随后 `inflate native bootstrap seed
     (Vela/LLVM-built compiler binary)`，没有 `bootstrap compiler`（`cl` 编
     vela.c）步骤；`RESULT: ok`，LLVM IR fixpoint **40,349,924 字节逐字节
     相同**；完整套件 **419 passed / 0 failed（419 checks，790 captures）**，
     含 `selfhost_fixpoint (generation 2 reproduces the LLVM IR byte for
     byte)`。
  2. `tools/build.ps1 -RegenerateSeed`：fixpoint 40,349,924 字节一致，日志
     `regenerated native bootstrap seed (2108746 bytes)`，写回最终入库种子
     （2,108,746 字节，SHA256 `A46E704A…`）。
  3. 再删除整个 `build/`，用最终入库种子从零构建：`RESULT: ok`，fixpoint
     **40,349,924 字节逐字节相同**；完整套件再次 **419 passed / 0 failed
     （419 checks，790 captures）**，含 `selfhost_fixpoint`。
- `tools/check-repository.ps1`：`871 tracked files, limit 5 MB ... RESULT: ok`
  （除唯一原生种子资产外无二进制/生成物入库）。
- 说明：刚重建的 `build/vela.exe` 与种子来源的旧第 2 代 exe 文件哈希不同（lld
  每次链接写入 PE 时间戳/非确定字节；体积同为 6,355,968 字节），两代编译器生成
  的 LLVM IR 逐字节相同——项目既有的 fixpoint 判据是 IR 一致。

### 仍未完成（明确不能宣称完整自举）
- 种子仍是 2.1MB 的预编译二进制资产。它不再是 C，但"真正最小 seed"（只含编译
  编译器所需子集的最小 Vela 引导编译器、或按需裁剪/可审计的小种子）尚未做；下一步
  计划是以当前 LLVM 构建种子为基线定义最小种子语言子集与体积/构建时间目标。
- C runtime/shim 语义仍在并被 MSVC `cl` 编译。当时（本轮之前）是
  `runtime/vela_llvm_runtime.c` 764 行、12 个 `vela_llvm_*` 导出 + 33 个 raw
  `vela_*` 导出（memory 7、thread/lock/condvar 12、async/Promise executor 14），
  `runtime/vela_runtime.h` 1556 行 static 语义 helper，`runtime/vela_llvm_shim.c/.h`
  约 3787 行 C；本轮把 memory 7 导出迁走并清理死 helper，见下一节。
- 构建工具链仍依赖 PowerShell 脚本、MSVC Build Tools（现在只编 C 对象）与 LLVM
  包（运行时加载 74MB `LLVM-C.dll`、`lld-link`、头文件）；尚无完全 Vela 的构建
  驱动与打包。
- 结论：**1.93MB 生成 C 编译器 seed 与 old-emitter→C 引导依赖已移除**；完整
  自举目标（无 C 语义 runtime、无 C 编译工具链、最小/无预编译 seed）**仍未达成**。

## 配套事实

- 最新重建（2026-12-26 memory helper 切片后）`runtime/vela_llvm_runtime.c` 718 行，
  `vela_llvm_*` 导出 12 个、raw `vela_*` 导出 26 个
  （`llvm-nm --defined-only --extern-only build/vela_llvm_runtime.obj` 验证）；
  `runtime/vela_runtime.h` 1269 行（净删 287 行死 legacy static helper），
  `vela_llvm_shim.c/.h` 合计 3787 行。bootstrap 资产是
  `compiler/bootstrap/vela-seed.exe.gz`（见下节与 memory 切片节的最新值）；
  `compiler/bootstrap/vela.c`（1,932,946 字节 / 29,851 行）已删除。
- 这轮**没有**完成 C 运行时移除，也没有提交网络实现；已提交的 `bytes`/
  `encoding`/`path` 是 Vela 源码基础模块，仍调用现有内建，不能当作运行时自举
  完成。去 C 导出目前完成 bool 文本、字符串相等、abs/移位、floor 除法取余、
  字节/字符索引、边界/窄化检查、checked add/sub/mul、整数幂、str→C 串转换、
  字面量/切片/拼接、整数文本、runtime unescape 十四个迁移点、panic(str) 与带
  file/line 的通用 panic 的文本输出/退出（改用 warn_* + libc `exit(2)`），并删掉
  三个死导出；此前迁移 `intern`/`interned` 两个导出，本轮再删掉七个整数/布尔/
  分隔符输出导出；本轮再迁移六个字符串/浮点/警告输出导出。当前剩余 12 个
  `vela_llvm_*` 导出只有 arena_alloc、runtime_init、set_args、arg/argc、env/now、
  read_text/write_text、run_command、file_remove/file_rename；raw 导出最新为 26 个
  （见 memory 切片节）。五个条件变量适配只做 Win32 ABI 映射。字符串分配/拼接/切片/
  字节索引/整数文本和输出格式化已经迁到 Vela 后端，不再列为待办。网络只有数值
  IPv4 的阻塞 TCP 起步，同步已有互斥锁/条件变量/有界 word 通道；但没有静态
  Send/Sync、类型化通道与所有权；成熟容器、日期时间、错误体系等 stdlib 缺口
  仍远未补齐。

## 内存原语去 C 导出：raw memory helpers 迁入 LLVM 生成码（task-17 下一增量，2026-12-26）

### 迁移范围与语义
- `library/std/src/mem/mod.vel` 的 7 个 `extern c` 原语由 `runtime/vela_llvm_runtime.c`
  导出迁为 LLVM 后端每模块生成的 internal 函数 `vl$mem_alloc` / `vl$mem_release` /
  `vl$mem_load_i64` / `vl$mem_store_i64` / `vl$mem_load_u8` / `vl$mem_store_u8` /
  `vl$mem_copy`（`ll_emit_mem_helpers` / `ll_mem_helper_body`），语义与原 C 包装完全一致：
  - `vela_alloc(n)`：`n <= 0` 返回 0；否则 `malloc(n)` 转整数地址（UCRT `malloc`）。
  - `vela_release(p)`：`p == 0` 不做事；否则 `free`（UCRT `free`）；总返回 0。
  - `vela_load_i64(p)` / `vela_load_u8(p)`：`p == 0` 返回 0；否则直接 LLVM load（u8 零扩展）。
  - `vela_store_i64(p,v)` / `vela_store_u8(p,v)`：`p == 0` 返回 0；否则存 i64 / 截低 8 位后
    store i8，返回 1。
  - `vela_copy(dst,src,n)`：任一侧为 0 或 `n <= 0` 返回 0；否则 UCRT `memmove`（可重叠），
    返回 dst。
- LLVM 后端在 `ll_call_expr` 对 extern-c callee 按符号名（`ll_fn_name`）把上述 7 个名字
  重定向到生成的 helper；不再声明/链接 C 侧 `vela_alloc` 等符号。调用点是 `std.mem` 的
  `extern c` 声明以及直接声明它们的外部程序（如 `tests/cases/core/addr_of_element.vel`），
  两者都走同一名字重定向。helper 的选择由 `op` 参数（0..6）完成，每模块各生成一份。
- 仅剩的 UCRT 外部调用是 `malloc`/`free`/`memmove`（无新增 C runtime 符号、无 wrapper
  改名）。`runtime/vela_llvm_runtime.c` 删除这 7 个导出与对应注释块，文件 764→718 行、
  28,054→27,081 字节；`#define VELA_NO_MEM_WRAPPERS` 随之移除。
- **顺带清理死 legacy static helper**（`runtime/vela_runtime.h`）：
  - 删除 raw-memory 的 C 副本（`#ifndef VELA_NO_MEM_WRAPPERS` 块，75 行；旧 C 后端
    路径，现已无调用方）；
  - 删除旧 async/args/dispatch 实现（`vela_future_rec`、`vela_future_body`、
    `vela_impl_args_new/set`、`vela_args0..4`、`vela_impl_args_free`、`vela_impl_disp0..4`、
    `vela_impl_future_start`、`vela_impl_future_wait`，197 行）与 `VELA_NO_THREAD_WRAPPERS`
    下的同名 wrapper（`vela_future_start/wait`、`vela_args_new/free`、`vela_disp0..4`，
    15 行）——新 Promise executor（`vela_async_start` 等）已取代它们，仓库无引用；
  - 头文件 1556→1269 行、61,284→51,745 字节（净 -287 行）。保留仍被
    `vela_llvm_runtime.c` 调用/导出的 thread/lock/condvar/cpu_count static 实现与 wrapper。

### 导出计数（`llvm-nm --defined-only --extern-only build\vela_llvm_runtime.obj`）
- 之前：`vela_llvm_*` 12 个；raw `vela_*` 33 个。
- 之后：`vela_llvm_*` 12 个（未动：arena_alloc/runtime_init/set_args/arg/argc/env/now/
  read_text/write_text/run_command/file_remove/file_rename）；raw `vela_*` **26 个**
  （删 7：alloc/release/load_i64/store_i64/load_u8/store_u8/copy）。26 个 = thread/lock/
  condvar/cpu_count 12 个 + async/Promise executor 14 个。
- `runtime/vela_llvm_runtime.c` 718 行；`runtime/vela_runtime.h` 1269 行；
  `vela_llvm_shim.c/.h` 3046+741=3787 行不变。生成 IR 中 `vela_alloc` 等 7 个旧符号
  不应再出现（`llvm-nm` 的 obj 导出清单与测试均无它们）。

### 构建/测试证据
- 先合并 main `81ef816`（async、strings/text/IO、新种子）得到 merge `089873d`（无冲突）。
- 修改后端后以旧种子构建：`tools/build.ps1` → `RESULT: ok`，LLVM IR fixpoint
  **43,404,921 字节逐字节相同**（`emit-llvm` 打印 O2 后 IR：编译器自身不调用
  std.mem，新增的 internal `vl$mem_*` 被优化掉，故两代 IR 仍一致）。
- 按版本耦合流程把刚构建的 stage2 `build/compiler.exe`（6,805,504 字节，SHA256
  `D6F0163588893338219F57A06C9E121A070784D532ACABEE2C39CC8D8AE5278E`）作为 interim
  seed 压缩写回，再跑 `tools/build.ps1 -RegenerateSeed`：fixpoint 43,404,921 字节一致，
  日志 `regenerated native bootstrap seed (2249855 bytes)`；最终入库种子
  `compiler/bootstrap/vela-seed.exe.gz` 2,249,855 字节，SHA256
  `2B22F44842B415A3D0FC6825F641F062925C13DA29BB50641BEBA277B0E027AF`。
- 定向：`mem_library`（compiled）通过；`addr_of_element`（直接 extern-c
  `vela_store_i64`）通过。
- `tests/run.ps1 -UpdateDigests -Quiet`：摘要锁只更新 `lex vm` / `parse vm` 两行
  （linked compiler source 的 lexer/parser 摘要随 `llvm_backend.vel` 变化）；
  随后完整套件 **430 passed / 0 failed（430 checks，816 captures）**，含
  `selfhost_fixpoint (generation 2 reproduces the LLVM IR byte for byte)`。
- IR 检查：`build/vela.exe emit-llvm examples/mem.vel` 的产物中旧 7 个
  `vela_alloc/.release/.load_i64/.store_i64/.load_u8/.store_u8/.copy` 符号出现
  0 次；外部只剩 UCRT `malloc`/`free`（`declare`）与 `llvm.memmove` 内建；
  helper 被 O2 内联（可见 `vl$mem_alloc`/`vl$mem_release`/`vl$mem_copy` 内联块
  标签，load/store 折成普通访存）。
- `tools/check-repository.ps1`：`871 tracked files, limit 5 MB ... RESULT: ok`
  （唯一 tracked 二进制仍是原生种子）。

## 类型化 raw pointer 运行时 helper 去 C 导出（task-17 再下一增量，2026-12-26）

### 迁移范围
- 合并 main `ccd86b8`（async 取消/TaskGroup、FFI unsafe 边界、typed raw pointers、
  pkg manifest、AST 上限 139,264）得到 `933bbd6`（无冲突），baseline 重建 fixpoint
  46,338,810 字节一致。main 的 typed raw pointers 切片在 `runtime/vela_llvm_runtime.c`
  留下 9 个 `vela_ptr_*` 导出：`vela_ptr_alloc_int/u8/i32/float`、
  `vela_ptr_null_int/u8/i32/float`、`vela_ptr_sum_i64`；`library/std/src/mem/mod.vel`
  以 `unsafe extern c def` 声明前 8 个，`tests/cases/core/ptr_basic.vel` 直接声明
  `vela_ptr_sum_i64`。
- 本轮把这 9 个导出全部迁进 LLVM 后端生成的 internal helper：
  - `vl$ptr_alloc_int` / `_u8` / `_i32` / `_float`（`ll_ptr_alloc_body`，scale 8/1/4/8）：
    `n <= 0` 返回空指针（`inttoptr i64 0 to ptr`）；否则 `malloc(n * scale)` 返回 `ptr`
    （UCRT malloc）。
  - `vl$ptr_null`（`ll_ptr_null_body`）：返回空指针；四个 null 名字都重定向到它。
  - `vl$ptr_sum_i64`（`ll_ptr_sum_body`）：`p == null` 或 `n <= 0` 返回 0；否则入口块
    alloca 保存 i/s，循环 `i = 0..n-1` 累加 `p[i]`（i64 load + add），返回和。
  - `ll_call_expr` 的 extern-c 符号名重定向扩展到这 9 个旧拼写；`ll_emit_ptr_helpers`
    在 `ll_program` 里随其他生成 helper 一起每模块发射一次（internal）。
  - 与旧 C 实现语义一致（负数/0 计数、空指针、普通 i64 乘法/求和，无额外检查）。
- `runtime/vela_llvm_runtime.c` 删除 9 个 wrapper 及注释块：1101→1063 行、
  40,760→39,710 字节。仅剩外部调用 UCRT `malloc`。`runtime/vela_runtime.h` 本轮未改
  （1269 行 / 51,745 字节）；`vela_llvm_shim.c/.h` 3046+741=3787 行不变。
- 其余 24 个 raw `vela_*`（thread_spawn/join、lock_* 4、cond_* 5、cpu_count = 12；
  async_set_file、promise_new/fulfill、async_start、task_ctl、future_await、async_fail、
  then/map/flat_map/recover/block_on = 12）与 12 个 `vela_llvm_*` 导出未动。

### 导出计数（`llvm-nm --defined-only --extern-only build\vela_llvm_runtime.obj`）
- 之前（合并 main 后实测）：`vela_llvm_*` 12，raw `vela_*` 33。
- 之后：`vela_llvm_*` 12（未动），raw `vela_*` **24**（删 9：ptr_alloc_int/u8/i32/float、
  ptr_null_int/u8/i32/float、ptr_sum_i64）。24 = thread/lock/condvar/cpu_count 12 +
  async/Promise executor 12。
- `llvm-nm` 的 obj 导出清单不再含任何 `vela_ptr_*` 符号。

### 构建/测试证据
- 实现后 `tools/build.ps1`：`RESULT: ok`，LLVM IR fixpoint **46,397,213 字节逐字节
  相同**（旧 seed 直接通过：编译器自身不用 typed ptr helper，新增 internal helper
  被 O2 DCE；IR 相对 baseline 的增量来自编译器源码新增的 ll_ptr_* Vela 函数本身）。
- 版本耦合种子流程：把新 stage2 `build/compiler.exe`（7,247,360 字节，SHA256
  `CE782C33FF2D03895EC5A942BE92E2678AE92808603571BD7306093665427BAD`）作为 interim
  seed 写回，再 `tools/build.ps1 -RegenerateSeed`：fixpoint 46,397,213 字节一致，
  日志 `regenerated native bootstrap seed (2390761 bytes)`；最终种子
  `compiler/bootstrap/vela-seed.exe.gz` 2,390,761 字节，SHA256
  `EE156F9EE97C5D75E466E4484352699F7B53B594A4A03CD680FA4CDB9F8A8C9F`。
- 定向：`ptr_basic`（compiled）通过。
- `tests/run.ps1 -UpdateDigests -Quiet`：摘要锁只更新 `lex vm` / `parse vm` 两行；
  随后完整套件 **453 passed / 0 failed（453 checks，853 captures）**，含
  `selfhost_fixpoint (generation 2 reproduces the LLVM IR byte for byte)`。
- IR 检查：`build/vela.exe emit-llvm tests/cases/core/ptr_basic.vel` 的产物中 9 个旧
  `vela_ptr_*` 符号出现 0 次；`vl$ptr_alloc_*` 以 O2 内联块标签出现（`vl$ptr_null`
  折成空指针字面量，`vl$ptr_sum_i64` 循环内联），外部只剩 UCRT `malloc`（`declare`）。
- `tools/check-repository.ps1`：`989 tracked files, limit 5 MB ... RESULT: ok`
  （唯一 tracked 二进制仍是原生种子）。

## host/startup（args/env/now）去 C 导出（task-17 再下一增量，2026-12-26）

### 迁移范围
- 合并 main `5667c3a`（task-21 runtime handle table/token exports、BSS arena、std 库
  String/TextBuilder/List/Map、typed file IO）得到 `7f681a7`（无冲突）；baseline 重建
  实测 `vela_llvm_*` 15 + raw `vela_*` 24 = 39 个导出（`vela_llvm_runtime.c` 1533 行、
  54,851 字节；8 个新的 `vela_rt_*` 表 helper 是 `static`，不在导出面），baseline
  IR fixpoint 46,785,483 字节一致。
- 本轮迁走 5 个 host/startup C 导出：`vela_llvm_set_args`、`vela_llvm_argc`、
  `vela_llvm_arg`、`vela_llvm_env`、`vela_llvm_now`（无 wrapper 改名）。LLVM 后端改为：
  - `ll_host_globals` 在模块里生成两个零初始化 global：`vela.host.argc`（i64）与
    `vela.host.argv`（ptr）。`ll_entry` 不再调用 set_args，而是把 main 的 argc 零扩展成
    i64 存入 `vela.host.argc`、argv 指针存入 `vela.host.argv`，然后照旧调
    `vela_llvm_runtime_init`（C；BSS arena 初始化保留）。
  - `vl$argc`（`ll_argc_body`）：读 `vela.host.argc`。
  - `vl$arg`（`ll_arg_body`，签名不变：sret str, i64 index, ptr file, i32 line）：界检查
    i<0 或 i>=argc → 走与数组界检查相同文案的 panic（`index <i> out of range for array
    of length <n> (the compiler could not prove this index in range)`，路径/行号取自调用点
    pfile/line，经 `ll_panic_at` 用 strlen+int_text 打印后 exit 2）；否则 `argv[i]` 做
    strlen，得到指向参数字符串的 `str` 切片。
  - `vl$env`（`ll_env_body`，sret str, ptr name slot）：name.len<=0 或 >=256 → 空串
    `{null,0}`；否则用 `ll_cstr_copy` 取 NUL 结尾名，调 UCRT `getenv`；null → 空串；
    非 null → `str{ptr, strlen}`。
  - `vl$now`（`ll_now_body`）：kernel32 `GetSystemTimePreciseAsFileTime` 写入 8 字节 slot →
    FILETIME 100ns ticks since 1601；减 `116444736000000000` 得 1970 起 ticks，`sitofp`→
    double × 1e-7 秒。与旧 `timespec_get` 实现同为 1970 epoch 的 double 秒。
  - 声明改为 `vl$env`/`vl$argc`/`vl$arg`/`vl$now`（helper 用 `vshim_fn_set_internal` 标
    internal），新增 UCRT `getenv`/`strlen` 与 kernel32 `GetSystemTimePreciseAsFileTime`
    的 `ll_declare`；LG 追加 5 字段（f_getenv、f_strlen、f_timespec_get（现声明
    GetSystemTimePreciseAsFileTime）、g_argc、g_argv），`ll_zero` 103→108 项。调用点
    （B_ARGC/B_ARG/B_ENV/B_NOW 及 sret 形状）完全不变。
- `runtime/vela_llvm_runtime.c` 删除 5 个导出及旧注释：1533→1514 行，54,851→54,397 字节。
  `runtime/vela_runtime.h` 本轮未改（1294 行 / 53,041 字节；其中 vela_now/set_args/argc/arg/env
  静态旧 helper 已无调用者，留待后续清理）；`vela_llvm_shim.c/.h` 3046+741=3787 行不变。

### 导出计数（`llvm-nm --defined-only --extern-only build\vela_llvm_runtime.obj`）
- 之前（合并 5667c3a 后实测）：`vela_llvm_*` 15，raw `vela_*` 24，合计 39。（lead 给的
  47 = 39 + 8 个 `static vela_rt_*` 表 helper，它们不是导出；本树实测以 nm 为准。）
- 之后：`vela_llvm_*` **10**（arena_alloc, runtime_init, read_text, write_text,
  run_command, file_remove, file_rename, rt_new, rt_int, rt_text），raw `vela_*` **24**
  （thread/lock/condvar/cpu_count 12 + async/Promise 12），合计 34。删 5：set_args, argc,
  arg, env, now。`vela_llvm_rt_new/int/text` 与 BSS arena、rt 表未动（`runtime_handle_growth` 通过）。
- 仍剩的外部 ABI：UCRT malloc/free/memmove/getenv/strlen、kernel32
  GetSystemTimePreciseAsFileTime（时间仅此一处；rt/线程/文件/async 仍用各自 OS API）。

### 构建/测试证据
- **引导耦合（本轮首次遇到）**：旧 seed（main 5667c3a 的种子）编译任何程序都会调用被删的
  `vela_llvm_set_args`/`arg`/`argc`/`env`/`now` C 导出，所以旧 seed 不能直接链接新 runtime。
  未在正式 runtime 中保留兼容导出；引导过程：
  1. 暂把 runtime C 还原为 HEAD（旧导出仍在），旧 seed + 旧 runtime 构建：编译通过，产生新
     stage2-a（7,326,208 字节，sha256 `95A19989C06FEA9A35EB0D639603B809836BD70DDE4872743CAA96E635CFF8E8`）；
     IR fixpoint 预期不一致（bootstrap 46,874,231 vs stage2 46,882,849：旧种子发 `vela_llvm_*`
     调用、新编译器发生成 helper），脚本按设计报 fixpoint failed 但留下 stage2-a。
  2. 恢复新 runtime C（无 5 导出），gzip stage2-a 为 interim seed。stage2-a 的生成 `vl$now`
     发 `timespec_get` 调用，但 MSVC UCRT 的 timespec_get 是 `static __inline`（time.h），不是
     可链接符号 → 链接 stage2-b 报 `undefined symbol: timespec_get`。故把 `ll_now_body` 改为
     kernel32 `GetSystemTimePreciseAsFileTime`（同上），并**临时**在 runtime C 加
     `timespec_get` 兼容符号（`#define timespec_get vela_bootstrap_timespec_get_inline` 让
     UCRT inline 改名，再 `#undef` 定义真实符号）让 stage2-a 能链接；用 stage2-a 编译新源
     得到 stage2-b（7,326,208 字节，sha256
     `70A8480E3D3B557C7B3D50915541890A2D41DD03F4314A406FFB4F24B50A91F6`；fixpoint 仍预期不一致：
     46,880,937 vs 46,880,841）。
  3. 从 runtime C 删掉临时 timespec_get shim（恢复干净新 runtime C），gzip stage2-b 为
     interim seed，跑 `tools/build.ps1 -RegenerateSeed`：`RESULT: ok`，LLVM IR fixpoint
     **46,880,841 字节 identical**，日志 `regenerated native bootstrap seed (2412252 bytes)`；
     最终种子 `compiler/bootstrap/vela-seed.exe.gz` 2,412,252 字节，sha256
     `D8DC714F62213A6B2E41AE319E57C02F32651FB5427F75B6922E14380105380E`。提交内容不含任何
     临时代码/临时符号（runtime C 无 timespec_get/TEMP 字样）。
- 定向：`tests/run.ps1 -Filter time_`（time_library、time_utc、runtime_handle_growth）通过；
  `-Filter host_`（host_roundtrip、host_builtins、selfhost_fixpoint）通过（compiled + interpreted）。
- `tests/run.ps1 -UpdateDigests -Quiet`：摘要锁只更新 `lex vm` / `parse vm` 两行
  （lex 789816810→706955414，parse 574081676→705999254）；随后完整套件 **460 passed /
  0 failed（460 checks，868 captures）**，含
  `selfhost_fixpoint (generation 2 reproduces the LLVM IR byte for byte)`。
  `tests/run_tests.vel` 自身用 `arg(1)` 取模式，整套运行即验证 `vl$arg` 的正常路径。
- IR 探针（`build/vela.exe emit-llvm`）：`host_surface_roundtrip.vel` 中旧 5 个
  `vela_llvm_{set_args,argc,arg,env,now}` 出现 0 次；`vl$env` 以 O2 内联块出现，`getenv`/`strlen`
  只剩 `declare`；`time_utc.vel` 的 `vl$now` 内联为 `GetSystemTimePreciseAsFileTime` 调用；
  `host_builtins.vel` 的 `vl$argc` 内联为读 `vela.host.argc`（`vela.host.argv` 由入口写入）。
- `tools/check-repository.ps1`：`1017 tracked files, limit 5 MB ... RESULT: ok`
  （唯一 tracked 二进制仍是原生种子）。

## file/process IO（read_text/write_text/run_command/file_remove/file_rename）去 C 导出（task-17 再下一增量，2026-12-26）

### 迁移范围
- 合并 main `1a9e590`（含上一轮 host/startup 迁移与 docs 刷新）得到 `f254d7e`（无冲突；
  除 docs/FEATURE_GAP_MATRIX.zh-CN.md 外无差异）；基线即 main 已验证的 460/460、
  fixpoint 46,880,841、`vela_llvm_*` 10 + raw 24 = 34 个导出。
- 本轮迁走 5 个 file/process C 导出（无 wrapper 改名）：`vela_llvm_read_text`、
  `vela_llvm_write_text`、`vela_llvm_run_command`、`vela_llvm_file_remove`、
  `vela_llvm_file_rename`。LLVM 后端改为生成 internal helper：`vl$read_text`、
  `vl$write_text`、`vl$run_command`、`vl$file_remove`、`vl$file_rename`
  （`ll_read_text_body` / `ll_write_text_body` / `ll_run_command_body` /
  `ll_file_remove_body` / `ll_file_rename_body` + `ll_emit_io_helpers`，由 `ll_program`
  调用）。语义逐条对齐旧 C 实现：
  - `read_text(path)`：path.len<=0 或 >=4096 → 空串；`fopen(cstr(path), "rb")`；失败/空文件/
    `ftell <= 0` 或 >256MB → 空串；`fseek(END)`/`fseek(SET)`；`malloc(n+1)` + `fread` 短读 →
    `fclose` 后空串；成功返回 `str{mem, n}`（旧实现用 permanent arena，此处 malloc 同样进程级
    不释放）。`ftell`/`fseek` 按 Windows `long` = i32 声明（offset 为 i32）。
  - `write_text(path, body)`：path 界检查 → false；`fopen(cstr(path), "wb")` 失败 → false；
    body.len>0 时 `fwrite != len` → `fclose` 后 false；否则返回 `fclose(f)==0`（i1）。
  - `run_command(cmd)`：len<=0 或 >=4096 → -1；`fflush(stdout)`、`fflush(stderr)`；
    `system(cstr(cmd))`（i32 → sext i64）；`fflush(stdout)`；返回状态。
  - `file_remove(path)`（extern c，参数为 C 字符串指针）：null/空串 → 0；
    `RemoveDirectoryA(path)` 成功 → 1；否则 `DeleteFileA(path)` ? 1 : 0。
  - `file_rename(from,to)`：任一 null/空串 → 0；`MoveFileExA(from,to,0)` !=0 ? 1 : 0。
  - 声明改为 `vl$read_text`/`vl$write_text`/`vl$run_command`（形状不变）；新增
    `vl$file_remove`/`vl$file_rename` 字段并在 `ll_call_expr` 的 extern-c 符号重定向链里把
    `vela_llvm_file_remove`/`vela_llvm_file_rename` 指过去；新增 UCRT `fopen`/`fread`/
    `fclose`/`fseek`/`ftell`/`system` 与 Win32 `RemoveDirectoryA`/`DeleteFileA`/`MoveFileExA`
    的 `ll_declare`（`fwrite`/`fflush`/`__acrt_iob_func` 复用已有）。LG 追加 11 字段
    （f_file_remove, f_file_rename, f_fopen, f_fread, f_fclose, f_fseek, f_ftell, f_system,
    f_rmdir_a, f_delete_a, f_movefile_a），`ll_zero` 108→119 项。
- `runtime/vela_llvm_runtime.c` 删除 5 个导出及 host-surface 旧注释块：1514→1475 行、
  54,397→52,906 字节。`runtime/vela_runtime.h` 删除已无调用者的死静态 helper：
  `vela_now`、`vela_argc_static`/`vela_argv_static`/`vela_set_args`/`vela_argc`/`vela_arg`、
  `vela_env`、`vela_run_command`、`vela_cstr`、`VELA_READ_MAX`、`vela_read_text`、
  `vela_write_text`、`vela_list_dir`（含 Win32 `vela_find_data` 与 FindFirstFileA/FindNextFileA/
  FindClose/RemoveDirectoryA/DeleteFileA/MoveFileExA 原型块）、文件块的非 Win32 stub、以及
  `#ifndef VELA_NO_LLVM_WRAPPERS` 的 `vela_llvm_list_dir/file_remove/file_rename` 静态包装：
  1294→1037 行、53,041→41,909 字节（CRLF 保留）。`vela_llvm_shim.c/.h` 3046+741=3787 行不变。
- 外部 ABI：UCRT `fopen/fread/fwrite/fclose/fseek/ftell/fflush/system` + Win32
  `RemoveDirectoryA/DeleteFileA/MoveFileExA`（以及已有的 malloc/free/memmove、getenv/strlen、
  GetSystemTimePreciseAsFileTime）。`vela_llvm_rt_new/int/text`、rt 句柄表、BSS arena、
  thread/lock/condvar、async 执行器均未动。

### 容量提升（本轮新增；与 parked team/refs 布局一致）
- 增量前主线的 linked compiler 已到 138,685/139,264 nodes、262,002/262,144 tokens，仅余几十
  个名额；本切片在 `llvm_backend.vel` 新增约 450 行 helper 代码后直接触顶：先
  `syntax error: too many tokens`（旧 seed 在 35,266 行处），提升 token 后
  `syntax error: this file has too many syntax nodes`（35,008 行）。
- 采用 parked 容量布局（与团队 refs/selfhost 分支一致，便于后续合并）：
  - token 池 262,144 → **393,216**：`lexer.vel` 的 `cx.ntok >= 393216` 检查；
    `Array[int, 1572864]`（tk）→ `Array[int, 2359296]`（lexer/driver/parser 全部签名）。
  - float 池 `Array[float, 262144]` → `Array[float, 393216]`（tkf/flt 等，全部签名）。
  - `NODE_MAX` 139,264 → **147,456**；`nd: Array[int, 1392640]` → `Array[int, 1474560]`
    （10 个文件）；literal/struct 缓存 `140288` → **148480**（`lit`/`sty`，llvm_backend）。
  - `MEM_LIBROOT` 1,560,000 → **1,580,000**：第二节点 bank `MEM_NT2=1,432,000` 现在
    容纳 16,384 条记录，结束于 1,563,072，仍低于新的 MEM_LIBROOT 与 PKG_OPT(1,595,000)；
    第一 bank `MEM_NT=1,600,000` 不变；内存数组总大小 `MEM_SIZE=3,741,696` 不变。
- 这些是数值/容量改动，之后的不变式由 460 项用例与 fixpoint 验证（旧/新编译器对同一源码
  输出一致）。

### 引导（三段 interim seed；旧 seed 的容量上限是编译进去的）
旧 seed（main `1a9e590`，24 行前的 token 262,144 / 节点 139,264）无法 lexer/parse 变大后的
compiler 源，所以逐步换种子（每步仍用旧 C 运行时仅在需要旧 C 符号名的阶段）：
1. **seed-I（提 token）**：临时把 source 换成 HEAD 版 `llvm_backend.vel`（旧 C 调名，无新 IO
   helper）+ 只提 token 的 lexer/parser/driver/state；用旧 seed + 旧 runtime 构建 → RESULT ok，
   fixpoint 46,880,841 identical（容量常量不出现在 post-O2 IR 里）；新 seed-I 7,326,208 字节，
   sha256 `89C79329B6371C19505EF74A9F06FB0F44845B6D61B732ABE8DC20A3CF15F602`。
2. **seed-I''（提 token + 节点，采用 parked 布局）**：把 NODE_MAX/nd/lit/sty/MEM_LIBROOT/flt
   全部提到最终布局（仍用 HEAD 版 backend），用 seed-I 构建 → RESULT ok，fixpoint 46,880,841
   identical；新 seed-I'' 7,326,208 字节，sha256
   `68C1B711CC3E04457A74A0926B5C4C92449AAC2BA57E369AB9CB57C3D80A11CE`。
3. **stage2（新 backend + 旧 runtime）**：恢复新 `llvm_backend.vel`（本轮 IO helper + 容量布局），
   用 seed-I'' + 旧 runtime 构建。首次自编译暴露 `fseek` 的 `long`=i32 与 i64 实参不匹配
   （`argument 1: the callee takes i32 but the list has i64`），把两处 `fseek` offset 改为
   `const_i32(0)` 后通过；产出 stage2 7,350,784 字节，sha256
   `618CD025FBDFCF7BF44661794FF07A510D4179598722BF983A75BD4CBA2665CE`；fixpoint 预期不一致
   （bootstrap=旧 backend 的 vela_llvm_* 调名 47,010,513 vs stage2=新生成 helper 47,066,017）。
4. **最终 RegenerateSeed**：恢复新 `runtime/vela_llvm_runtime.c` 与 `runtime/vela_runtime.h`
   （无 5 个 IO 导出、header 已清死 helper），把 stage2 写入
   `compiler/bootstrap/vela-seed.exe.gz`，`tools/build.ps1 -RegenerateSeed` →
   `RESULT: ok`，LLVM IR fixpoint **47,066,017 字节 identical**，
   `regenerated native bootstrap seed (2419323 bytes)`；最终种子 2,419,323 字节，sha256
   `2A3FC1989852E8563C21090E5BFBF936052A0D5450592B5311A2AA1632C8905E`。
- 提交树不包含临时源或临时代码；`build/` 下的 WIP 副本均被 gitignore。

### 导出计数（`llvm-nm --defined-only --extern-only build\vela_llvm_runtime.obj`）
- 之前（合并后实测，与 main 一致）：`vela_llvm_*` 10（arena_alloc, runtime_init, read_text,
  write_text, run_command, file_remove, file_rename, rt_new, rt_int, rt_text）+ raw `vela_*` 24
  = 34。
- 之后：`vela_llvm_*` **5**（arena_alloc, runtime_init, rt_new, rt_int, rt_text）+ raw `vela_*`
  **24**（thread_spawn/join, lock 4, cond 5, cpu_count = 12；async_set_file, promise_new/
  fulfill, async_start, task_ctl, future_await, async_fail, then/map/flat_map/recover/block_on
  = 12）= **29**。删除 read_text/write_text/run_command/file_remove/file_rename 5 个。

### 构建/测试证据
- 定向：`tests/run.ps1 -Filter host_`（host_roundtrip、host_builtins、selfhost_fixpoint）通过；
  `-Filter fs_`（fs_library compiled）通过；`-Filter intern_runtime` 通过。
- IR 探针（`build/vela.exe emit-llvm`）：旧 5 个 `vela_llvm_*` 名在 host_roundtrip/fs 产物中
  出现 0 次；`vl$read_text`/`vl$write_text`/`vl$run_command`/`vl$file_remove`/`vl$file_rename`
  出现（fs.vel：5/9/3/4/3 次）；外部声明恰为 fopen/fread/fwrite/fclose/fseek/ftell/fflush/system
  与 RemoveDirectoryA/DeleteFileA/MoveFileExA（另有既有的 GetSystemTimePreciseAsFileTime）。
- `tests/run.ps1 -UpdateDigests -Quiet`：摘要锁更新（lex/parse vm 两行）；完整套件
  **460 passed / 0 failed（460 checks，868 captures）**，含
  `selfhost_fixpoint (generation 2 reproduces the LLVM IR byte for byte)`。
- `tools/check-repository.ps1`：`1017 tracked files, limit 5 MB ... RESULT: ok`
  （唯一 tracked 二进制仍是原生种子）。

## OS 并发适配器（thread / lock / condvar / cpu_count）去 C 导出（task-27，2026-12-26；合并 main 587aafd 后）

### 迁移范围
- 本切片先在 `63e71a3`（base `1a9e590`）完成并单独验证，随后合并 main `587aafd`
  （file/process IO 迁移：5 个 `vela_llvm_*` → `vl$read_text/write_text/run_command/
  file_remove/file_rename`，`vela_llvm_*` 10→5，raw 24 不变，总导出 29；`runtime.c`
  1475 行、`runtime.h` 1037 行；同一套 team/refs 容量布局）。合并冲突只在
  `llvm_backend.vel`（LG 字段表 / `ll_zero` / helper 段 / extern-c 重定向链 / `ll_program`
  的 emit 调用）、`state.vel` 注释、文档、digests 和种子；两侧全部保留：LG 追加 11 个
  file/process 字段 + 20 个 OS 字段（`ll_zero` 108+11+20 → 139 项），`ll_emit_io_helpers`
  与 `ll_emit_os_helpers` 都在 `ll_program` 里调用，`ll_call_expr` 重定向链同时含
  `vela_llvm_file_*`→`vl$file_*` 与 12 个 OS 名字→`vl$os_*`。
- 本轮删除 12 个 raw C 导出（无 wrapper 改名、无兼容导出）：
  `vela_thread_spawn`、`vela_thread_join`、`vela_lock_new`、`vela_lock_enter`、
  `vela_lock_leave`、`vela_lock_free`、`vela_cond_new`、`vela_cond_free`、
  `vela_cond_wait`、`vela_cond_wake_one`、`vela_cond_wake_all`、`vela_cpu_count`。
  `runtime/vela_llvm_runtime.c` 合并后 **1450 行 / 52,218 字节**（main 的 file/process 版
  1475 行删掉 thread 块 25 行）；`runtime/vela_runtime.h` 取 main 的 **1037 行 / 41,909 字节**
  （main 清掉 host/file 死静态 helper；本轮 OS 迁移没改 header——`vela_impl_thread_*`/
  `vela_impl_lock_*`/`vela_impl_cond_*`/`vela_impl_cpu_count` 静态实现与
  `VELA_NO_THREAD_WRAPPERS` 包装仍在且已无调用者，留待后续清理）；`vela_llvm_shim.c/.h`
  3787 行不变。
- LLVM 后端每模块生成 internal helpers（`ll_emit_os_helpers`，`vl$os_*`），只调用
  Win32/UCRT，语义取自被删 wrapper：
  - `vl$os_new()`：`malloc(8)` 后写一个零 i64，成功返回地址（int），malloc 失败→0。
    零字就是全部 `SRWLOCK_INIT`（互斥锁）与 `CONDITION_VARIABLE_INIT`（条件变量）：
    两种对象都是一个机器字，均没有初始化入口点。`vela_lock_new` 与
    `vela_cond_new` 共用它。
  - `vl$os_free(h)`：零句柄→0；否则 `free(h)`→1。`vela_lock_free` 与
    `vela_cond_free` 共用它（释放仍持有的锁或有活跃等待者的条件变量仍是调用者 bug）。
  - `vl$os_acquire(h)` / `vl$os_release(h)`：零句柄→0；否则
    `AcquireSRWLockExclusive` / `ReleaseSRWLockExclusive`→1（`vela_lock_enter/leave`）。
    SRWLOCK 非递归：`std.sync` 一直声明 non-recursive discipline，锁所有权/互斥语义
    按该契约保持；旧实现的 CRITICAL_SECTION 可重入只是 Windows 细节，测试不用递归加锁。
  - `vl$os_wake_one(h)` / `vl$os_wake_all(h)`：零句柄→0；否则
    `WakeConditionVariable` / `WakeAllConditionVariable`→1。无人等待的通知丢失
    （Win32 契约，谓词为真），与原实现相同。
  - `vl$os_wait(cv, lock)`：任一零句柄或 `SleepConditionVariableSRW(cv, lock,
    INFINITE, 0)` 失败→0，否则→1；等待原子释放 SRW 锁并在返回前重获，可伪唤醒
    （谓词循环是 `std.sync` 的契约）。
  - `vl$os_join(handle)`：`WaitForSingleObject(handle, INFINITE)`；仅 `WAIT_OBJECT_0`
    才 `CloseHandle` 并→1；零、无效或已消费句柄→0（Wait 失败不 CloseHandle）。
  - `vl$os_spawn(fn, arg)`：零入口→0；`malloc(16)` 失败→0；写 `{fn, arg}` 记录，
    `CreateThread(NULL, 0, vl$os_tbody, rec, 0, NULL)`；失败则 `free(rec)`→0，成功返回
    OS 句柄整数。`vl$os_tbody`（Win32 线程过程 `i32(ptr)`）读 fn/arg、`free(rec)`、
    以 `void (*)(int64_t)` 间接调用入口、返回 0。入口仍是函数值的 C 兼容 direct
    entry（命名 `def`；捕获 lambda 为 0 的既有边界不变）。
  - `vl$os_cpu()`：`GetSystemInfo` 写入 6×i64 的 SYSTEM_INFO 镜像（x86_64 48 字节），
    读 byte 32 的 `dwNumberOfProcessors`（i32）零扩展为 int。
  - `ll_call_expr` 按旧 `vela_*` 符号名重定向到这 11 个 helper（与 mem/ptr/host/io 家族
    同一机制，按名字，不按模块）；`LG` 追加 20 字段（`f_os_*` 11 + `f_win_*` 9），
    `ll_declare_rt` 声明 11 个 helper + 9 个 Win32 import
    （`CreateThread`、`WaitForSingleObject`、`CloseHandle`、`AcquireSRWLockExclusive`、
    `ReleaseSRWLockExclusive`、`SleepConditionVariableSRW`、`WakeConditionVariable`、
    `WakeAllConditionVariable`、`GetSystemInfo`）；无任何 `vela_thread/lock/cond/cpu_*`
    兼容声明保留。helper 在 `ll_emit_os_helpers` 最后生成（所有用户函数之后、
    `ll_entry` 之前，所以不保存/恢复 emitter 状态）；`ll_ok`/`ll_eq0`/`ll_imp`
    是小的 shim 包装，`ll_obegin` 负责定位+标 internal。
- C 侧剩余 external：UCRT `malloc`/`free`（既有）、kernel32 上述 9 个导入
  （CreateThread/WaitForSingleObject/CloseHandle/AcquireSRWLockExclusive/
  ReleaseSRWLockExclusive/SleepConditionVariableSRW/WakeConditionVariable/
  WakeAllConditionVariable/GetSystemInfo）。

### 容量与引导（合并 main 587aafd 后）
- main `587aafd` 已采用 team/refs 的容量布局（NODE_MAX 147456、nd 1474560、lit/sty
  148480、MEM_LIBROOT 1580000、token 393216、tk 2359296、tkf/flt 393216），与本分支
  `63e71a3` 的同一套布局数值一致；合并只保留本分支的 state.vel 注释（第二 bank 结束于
  1563072）。合并树 linked compiler 实测 **142,711 nodes / 266,263 tokens**
  （`build/vela.exe nodes/count build/compiler.vel`）：headroom 4,745 nodes / 126,953 tokens。
- 合并后无需再做过过渡种子：main `587aafd` 的已验证种子（2,419,323 字节，sha256
  `2A3FC1989852E8563C21090E5BFBF936052A0D5450592B5311A2AA1632C8905E`）已烘着新容量与
  file/process helper、没有 OS helper。直接以它为种子跑 `tools/build.ps1 -RegenerateSeed`：
  `RESULT: ok`，LLVM IR fixpoint **47,227,645 字节 identical**（编译器自身不调用
  `vl$os_*`，internal helper 被 O2 DCE；两代输出逐字节相同），
  `regenerated native bootstrap seed (2426056 bytes)`；最终种子
  `compiler/bootstrap/vela-seed.exe.gz` 2,426,056 字节，sha256
  `C28B0262865AE6409A9E1DBF0C562FD477CB1B695EE9CD55B745C8952A233696`；inflate 后
  `build/vela.exe` 7,375,872 字节，sha256
  `D93D62F9531DC94BCFA3B755B53FB39413EB63C1F4B42543AE835AE0FF034E1E`。
  在提交树上再跑一次 `tools/build.ps1 -RegenerateSeed` 同样通过（fixpoint 仍 47,227,645 identical；种子按该次产物重打包为 2,426,056 字节、sha256 `C28B0262...3696`，`build/vela.exe` sha256 `D93D62F9...4E1E`；PE 时间戳使二进制哈希与第一次构建不同，IR 相同）。提交树无临时符号/临时代码；digest 锁由合并后的 `UpdateDigests` 重算。
- 早先单分支（base `1a9e590`）的过渡引导记录保留在 git 历史 `63e71a3` 的提交信息里：
  过渡编译器（基线 + 容量布局）→ OS helper 源 → fixpoint 47,041,333 identical →
  seed 2,420,854 字节。

### 导出计数（`llvm-nm --defined-only --extern-only build\vela_llvm_runtime.obj`）
- 合并前（main `587aafd` 实测）：`vela_llvm_*` 5（arena_alloc, runtime_init, rt_new,
  rt_int, rt_text）+ raw `vela_*` 24 = **29**。
- 合并后：`vela_llvm_*` **5**（arena_alloc, runtime_init, rt_new, rt_int, rt_text）+
  raw `vela_*` **12**（async/Promise：async_set_file, promise_new, promise_fulfill,
  async_start, task_ctl, future_await, async_fail, then, map, flat_map, recover,
  block_on）= **17**。删 12：thread_spawn, thread_join, lock_new, lock_enter, lock_leave,
  lock_free, cond_new, cond_free, cond_wait, cond_wake_one, cond_wake_all, cpu_count。
  未动 file/process IO、rt 表、async/Promise 家族。

### 构建/测试证据
- `tools/build.ps1 -RegenerateSeed`（合并树）：`RESULT: ok`，fixpoint 47,227,645 字节
  identical，seed 2,426,056 字节（见上）。
- `tests/run.ps1 -UpdateDigests -Quiet`：摘要锁按合并源码重算（vm、vela_lexer、check、
  dump、eval、parser、resolve、vm_main、vm_state 的 lex/parse）；随后完整套件
  **460 passed / 0 failed（460 checks，868 captures）**，含
  `selfhost_fixpoint (generation 2 reproduces the LLVM IR byte for byte)`。
- 原生并发用例（编译+运行，实际走新 helper）：`thread_library`、`sync_condvar`、
  `sync_channel_mpmc`、`sync_channel_close` 全部 `ok`（`native` 模式只构建运行）。
- IR 探针（`build/vela.exe emit-llvm`）：`examples/thread.vel` 与
  `tests/cases/core/sync_condvar.vel` 的 IR 中旧 12 个 OS `vela_*` 符号出现 **0** 次，
  `vl$os_*` 出现（thread 42 处 / sync 43 处），Win32 import 出现（70 / 79 处）；
  `examples/fs.vel` 与 `host_roundtrip.vel` 中旧 5 个 `vela_llvm_*` file 符号出现 0 次，
  `vl$read_text` 等 `vl$io`（`vl$read_text`/`vl$write_text`/`vl$run_command`/
  `vl$file_remove`/`vl$file_rename`）与 Win32 文件 API 出现（fs 31 / host 12 处），
  两族 helper 在同一次构建里共存。
- `tools/check-repository.ps1`：`1017 tracked files, limit 5 MB ... RESULT: ok`
  （唯一 tracked 二进制仍是原生种子）。

### 语义边界与剩余债
- 锁从旧 CRITICAL_SECTION（递归）换成 SRWLOCK（非递归）；`std.sync` 文档契约一直是
  non-recursive discipline，所有测试与示例不递归加锁。这是本切片唯一有意的对象替换
  （lead 指定 SRWLOCK/CONDITION_VARIABLE）；其余句柄值、0 失败值、1 成功值、
  wait/wake/join 返回契约与旧 wrapper 相同。
- 仍剩 5 个 `vela_llvm_*`（arena_alloc/runtime_init/rt_new/rt_int/rt_text）+ 12 个 raw
  `vela_*`（async/Promise）；`vela_runtime.h` 1037 行（main 已清 host/file 死静态；OS
  线程/锁/条件的 static 旧实现仍在，已无调用者）；`vela_llvm_shim.c/.h` 3787 行；seed
  仍是预编译二进制（非最小 seed）；PowerShell/LLVM/MSVC 工具链仍在；**不是完整自举**。


## arena_alloc / runtime_init 去 C 导出 + AST/token 容量布局（task-26，2026-12-26）

### 迁移范围
- 基线 main `1a9e590`（460/460，fixpoint 46,880,841，seed 2,412,252）；当时
  `runtime/vela_llvm_runtime.c` 1514 行 / 54,397 字节、`runtime/vela_runtime.h`
  1294 行 / 53,041 字节，导出 `vela_llvm_*` 10 + raw `vela_*` 24 = 34。
- 删除 2 个 C 导出：`vela_llvm_runtime_init`、`vela_llvm_arena_alloc`（无 wrapper
  改名）。LLVM 后端改为每模块生成 internal `vl$runtime_init`（`void()`）与
  `vl$arena_alloc`（`ptr(i64)`）（`ll_runtime_init_body` / `ll_arena_alloc_body` /
  `ll_emit_arena_helpers`；`ll_arena_globals` 生成两个私有全局
  `vela.arena.bss` = `[268435456 x i8] zeroinitializer` 与 `vela.arena.state` =
  `[5 x i64]` {base, cap, used, committed, ready}）。外部调用只剩 UCRT
  `getenv`/`atol`/`memset`（O2 后为 `llvm.memset`）与 kernel32 `VirtualAlloc`。
- 语义同被删除的头文件实现：默认 256 MB BSS（`committed=cap`，不调 VirtualAlloc）；
  `VELA_ARENA_MB` 未设置/<=0/非数字回退 256；cap > 256 MB（如 257/300）走
  `VirtualAlloc(NULL, cap, MEM_RESERVE=0x2000, PAGE_NOACCESS=0x1)`，committed 从 0
  起按需以 1 MB 步进 `VirtualAlloc(base+committed, want-committed,
  MEM_COMMIT=0x1000, PAGE_READWRITE=0x4)`；分配 `off=(used+15)&~15`、
  `off+n>cap` 走 `arena exhausted (asked for N bytes, U of C used); raise it with
  VELA_ARENA_MB`，reserve 失败 `could not reserve the arena`、commit 失败
  `could not commit the arena`，均为 `at <runtime>:0`、exit 2；成功则
  `memset(p, 0, n)` 并写 `used = off + n`。
- `runtime/vela_llvm_runtime.c` 1514→1478 行（54,397→53,027 字节）；
  `runtime/vela_runtime.h` 1294→1167 行（53,041→48,387 字节）：删除主 arena 的
  `VELA_BSS_ARENA_BYTES`/`vela_bss_arena`/`vela_global_arena`/`vela_arena_ready`/
  `vela_arena_init`/`vela_arena_alloc`/`vela_arena_mark`/`vela_arena_release`/
  `vela_runtime_init`（保留 `struct vela_arena` 与 `vela_arena_commit` 供
  `vela_persist_alloc` 的持久串区使用），并清理已无引用的 legacy host static：
  `vela_now`、`vela_argc_static`/`vela_argv_static`/`vela_set_args`/`vela_argc`/
  `vela_arg`、`vela_env`。`vela_llvm_shim.c/.h` 未改（3046+741=3787 行）。
- 导出（`llvm-nm --defined-only --extern-only build/vela_llvm_runtime.obj`）：
  `vela_llvm_*` **10→8**（剩 read_text, write_text, run_command, file_remove,
  file_rename, rt_new, rt_int, rt_text），raw `vela_*` 24 不变
  （thread/lock/condvar/cpu_count 12 + async/Promise 12），合计 **34→32**；
  `vela_rt_*` 表 helper 仍为 static（0 导出）。`compiler/src/llvm_backend.vel`
  9898→10228 行。

### 容量布局（与 team/shos、team/refs 同一 parked 布局）
- 基线 main 链接编译器实测 138,685/139,264 节点、262,002/262,144 token（余量
  579/142）；本轮 helper 源码首次构建报 `too many syntax nodes`。统一为：
  `NODE_MAX()=147456`、`nd: Array[int, 1474560]`、LLVM 字面量/结构类型缓存
  `Array[int, 148480]`（`NODE_MAX()+1024`）、`MEM_NT2()=1432000`（第二 bank
  16,384 条，结束于 1,563,071）、`MEM_LIBROOT()=1580000`；token 池 **393,216**
  （`tk: Array[int, 2359296]`、`tkf`/`flt: Array[float, 393216]`，`push_tok`
  上限 393,216）。其它表/池与 `MEM_SIZE()=3741696` 未动。
- 引导过程（中途发现并修复 generated `vl$runtime_init` 的 ready 判定写成了
  `ready == 0` 取反，导致新 stage2 首次运行 cap=0 panic；已改为 `ready != 0`）：
  1. 原 main 种子（139,264 节点 / 262,144 token）先构建**仅容量布局变更**的源并
     `-RegenerateSeed`：IR fixpoint **46,881,287 字节一致**，过渡种子
     **2,412,238 字节**。
  2. 用过渡种子构建 arena 后端（runtime 临时保持 main 旧导出，因旧种子生成的
     代码仍调用 `vela_llvm_runtime_init`/`vela_llvm_arena_alloc`）；fixpoint 预期
     不一致（bootstrap 46,998,800 vs stage2 47,018,176），得到修复后的 stage2
     编译器（7,346,688 字节，sha256 `E82A054474E069FF019FB5676C5B346262519223A3D849C5A36BC8E84F172111`）。
  3. 恢复清理后的 runtime，以该 stage2 压缩为 interim seed，跑
     `tools/build.ps1 -RegenerateSeed`：`RESULT: ok`，LLVM IR fixpoint
     **47,018,176 字节逐字节一致**，入库种子 **2,421,049 字节**，sha256
     `E2F13492E320FE81DF8E381C3B9110921CB933F219C043888636BF9FCBF77879`。

### 验证证据
- 定向探针（`build/vela.exe build build/probes/*.vel`，构建产物不入库）：
  - `p_small`（`Array[int, 131073]`，1,048,584 字节）：默认/`VELA_ARENA_MB=0`/
    `=256` 打印 `5 0`、exit 0；`=1` → stderr
    `vela: panic: arena exhausted (asked for 1048584 bytes, 0 of 1048576 used); raise it with VELA_ARENA_MB` + `  at <runtime>:0`、exit 2。
  - `p_commit`（先 1,000,000 int 再 2,000,000 int）：默认、`=257`（两次 1 MB 步进
    commit）、`=300`、`=abc`（回退 256 MB）均打印 `11 33 0`、exit 0。
  - `p_big`（`Array[int, 40000000]` = 320,000,000 字节）：默认
    `asked for 320000000 bytes, 0 of 268435456 used`；`=257`
    `asked for 320000000 bytes, 0 of 269484032 used`；均 exit 2。
  - `p_hello`：默认与 `=300` 打印 `1`、exit 0；`=999999999` →
    `vela: panic: could not reserve the arena` + `  at <runtime>:0`、exit 2。
- IR 探针（`emit-llvm build/probes/p_small.vel`，54,308 字节）：旧名
  `vela_llvm_arena_alloc`/`vela_llvm_runtime_init` 出现 0 次；
  `@vela.arena.bss = private global [268435456 x i8] zeroinitializer`；存在
  `vl$runtime_init`（定义+调用）与 `vela.arena.state.*`（O2 拆成 5 个私有标量，
  ready 为 i1）；`vl$arena_alloc` 被 O2 内联；外部声明只有 `atol`/`getenv`/
  `VirtualAlloc` 与 `llvm.memset`。Fixpoint IR 中旧 arena 名 0 次，
  `vela.arena.bss`/`vl$runtime_init`/`vl$arena_alloc` 存在。
- `tools/check-repository.ps1`：`1017 tracked files, limit 5 MB ... RESULT: ok`
  （唯一 tracked 二进制仍是原生种子）。
- `tests/run.ps1 -UpdateDigests -Quiet`：摘要锁仅刷新 lexer/parser 相关 18 行
  （编译器源码 + 容量变化）；完整套件（`tests/run.ps1 -Quiet`）：
  **460 passed / 0 failed（460 checks, 868 captures）**，含
  `selfhost_fixpoint (generation 2 reproduces the LLVM IR byte for byte)`、
  `runtime_handle_growth`、`owned_text`、`io_file`、`collections_grow`、
  以及全部 `panic` 运行时用例（编译 panic + 解释器 panic）。
- 提交后以**入库种子**重新跑一次完整 `tools/build.ps1`（不带 `-RegenerateSeed`）：
  `RESULT: ok`，LLVM IR fixpoint **47,018,176 字节逐字节一致**，入库种子
  sha256 仍为 `E2F13492…`。

### 合并 main 587aafd 后的最终状态（task-26 合并提交）

- 合并 main 587aafd（file/process IO 迁移：5 个 C 导出 read_text/write_text/run_command/file_remove/file_rename → 生成 `vl$read_text`/`vl$write_text`/`vl$run_command`/`vl$file_remove`/`vl$file_rename`）后，两支 helper 并存于同一树：`compiler/src/llvm_backend.vel` LG **124 字段**（108 公共 + 11 IO + 5 arena）/`ll_zero` 124 参数，`ll_declare_rt` 同时声明两族，`ll_program` 依次 `ll_emit_io_helpers` 与 `ll_emit_arena_helpers`；`runtime/vela_llvm_runtime.c`、`runtime/vela_runtime.h` 同时不含 7 个 C 导出及其死 static（-25 行 cleanup 与 main 的 IO/legacy 清理相减）。
- 合并树实测：导出 **3 个 `vela_llvm_*`（rt_new/rt_int/rt_text）+ 24 raw `vela_*` = 27**；`runtime/vela_llvm_runtime.c` **1440 行 / 51,516 字节**、`runtime/vela_runtime.h` **956 行 / 39,074 字节**、`compiler/src/llvm_backend.vel` 10659 行；`vela_llvm_shim.c/.h` 3046+741=3787 行未变。容量仍为共享 parked 布局（NODE_MAX 147456、nd 1474560、lit 148480、MEM_LIBROOT 1580000、token 393216 / tk 2359296 / tkf,flt 393216）；合并源在 main 种子 147456/393216 下通过 `check linked compiler`（节点/ token 未超）。
- 合并引导（staged，无兼容导出）：main 种子（2,419,323 字节，仍生成旧 arena C 调用）先配 main runtime 构建合并源 → 预期 IR mismatch（bootstrap 47,192,521 vs stage2 47,211,907），得到合并 stage2 7,369,728 字节 sha256 `F473E6BBA5ADB6393788987017F2133F8B300DCF21160345799963CE5799AA70`；恢复合并后的干净 runtime，以该 stage2 为 interim seed（2,425,087 字节）跑 `tools/build.ps1 -RegenerateSeed` → **RESULT: ok，LLVM IR fixpoint 47,211,907 字节逐字节一致**，入库种子 **2,426,511 字节** sha256 `F114262AE15C782D25B93D5C60D13827B0DB6A0040C453B74881CEBCC4F1A087`。
- IR 检查：合并 fixpoint IR 中旧 arena 名 0 次、旧 IO 名 0 次；两族生成 helper 均在（`vl$runtime_init`/`vl$arena_alloc` + `vl$read_text`/`vl$write_text`/`vl$run_command`/`vl$file_remove`/`vl$file_rename`）。
- 合并树测试：`tests/run.ps1 -UpdateDigests -Quiet` 刷新 lex/parse 摘要并跑完整套件，结果见文末。

### 合并树测试结果

- 完整套件：**460 passed / 0 failed（460 checks, 868 captures）**，含
  `selfhost_fixpoint (generation 2 reproduces the LLVM IR byte for byte)`、
  `runtime_handle_growth`、`owned_text`、`io_file`、`collections_grow` 及全部
  panic 用例；`tests/golden/digests.txt` 仅按合并后编译器源刷新 3 行 lex/parse 摘要。
- 合并树 arena 探针（13 个 env 场景，merged `build/vela.exe`）：默认/0/256/abc →
  `5 0` / `11 33 0`；=1 → `arena exhausted (asked for 1048584 bytes, 0 of 1048576 used)`
  exit 2；=257/300 → VirtualAlloc commit 正常；`Array[int, 40000000]` → exhausted
  268435456 / 269484032；=999999999 → `could not reserve the arena`，exit 2；全部
  `at <runtime>:0`。
- `tools/check-repository.ps1`：1017 tracked files, limit 5 MB ... `RESULT: ok`。

### 合并 main 56204a9 后的最终状态（OS + IO + arena 三族并存，task-26 合并提交）

- 合并 main `56204a9`（team/shos OS 并发适配器迁移：12 raw `vela_*` 导出 → LLVM 生成
  `vl$os_new`/`vl$os_free`/`vl$os_acquire`/`vl$os_release`/`vl$os_wake_one`/
  `vl$os_wake_all`/`vl$os_join`/`vl$os_wait`/`vl$os_spawn`/`vl$os_tbody`/`vl$os_cpu`
  + `f_os_*`/`f_win_*` 20 字段；main 的 `runtime.c` 1450 行）后，三族生成 helper
  在同一树共存：`compiler/src/llvm_backend.vel` LG/ll_zero **144 字段**
  （108 公共 + 11 IO + 20 OS/Win32 + 5 arena），`ll_declare_rt` 声明三族，
  `ll_program` 依次 `ll_emit_os_helpers` → `ll_emit_io_helpers` →
  `ll_emit_arena_helpers`；`ll_call_expr` 重定向保留 IO/OS 旧拼写，arena 生成
  helper 不变。合并源在 main 种子（147456/393216）下通过 `check linked compiler`，
  共享 parked 容量布局未动（147456/1474560/148480/1580000/393216/2359296/393216）。
- 合并树实测：导出 **3 个 `vela_llvm_*`（rt_new/rt_int/rt_text）+ 12 个 raw
  `vela_*`（async/Promise）= 15**（main 17、合并前 team/shrt 27、基线 34）；
  `runtime/vela_llvm_runtime.c` **1415 行 / 50,806 字节**（main 1450；合并前
  team/shrt 1440）、`runtime/vela_runtime.h` **956 行 / 39,074 字节**（main 1037）、
  `compiler/src/llvm_backend.vel` 11029 行；`vela_llvm_shim.c/.h`
  3046+741=3787 行未变。
- 引导（staged，无兼容导出）：main 种子 2,426,056 字节配 main runtime 构建合并源
  → 预期 IR mismatch（bootstrap 47,359,685 vs stage2 47,379,073），得到合并
  stage2 7,397,376 字节 sha256 `4209742C8584E34AC583A2537FE3E964AB853EB92C53B6EFB288A3997C42A31B`；
  恢复合并后的干净 runtime（OS/IO/arena 三族均无 C 导出），以该 stage2 为 interim
  seed（2,431,316 字节）跑 `tools/build.ps1 -RegenerateSeed` → **RESULT: ok，
  LLVM IR fixpoint 47,379,073 字节逐字节一致**，入库种子 **2,432,750 字节**
  sha256 `23049C0A280F0799FB07A008F3BA57A7049CBC98F55FF451CD252FCA12FEF6DB`。
- IR 检查（fixpoint-stage2.ll）：旧 arena 名（`vela_llvm_arena_alloc`/
  `vela_llvm_runtime_init`）0 次，旧 IO 名（`vela_llvm_read_text` 等）0 次，旧 OS
  名（`vela_thread_spawn`/`vela_lock_enter`/`vela_cond_wait`/`vela_cpu_count` 等）
  0 次；三族生成 helper 均在（arena `vl$arena_alloc`/`vela.arena.bss` 131 处、
  IO `vl$read_text` 38 处、OS `vl$os_new`/`vl$os_spawn`/`vl$os_cpu` 6 处）。
- 测试：`tests/run.ps1 -UpdateDigests -Quiet`（digests 由合并源刷新 lex/parse 2 行）
  → **460 passed / 0 failed（460 checks, 868 captures）**，含
  `selfhost_fixpoint (generation 2 reproduces the LLVM IR byte for byte)`、
  `runtime_handle_growth`、`owned_text`、`io_file`、`collections_grow`、全部 panic
  用例与 thread/sync 用例；合并树 arena 探针 13 个 env 场景复验一致（BSS 默认/回退、
  `=1` exhausted asked 1048584, 0 of 1048576 exit 2、`=257/300` VirtualAlloc commit、
  40000000-int exhausted 268435456/269484032、999999999 could not reserve；全部
  `<runtime>:0`）。
- `tools/check-repository.ps1`：`1017 tracked files, limit 5 MB ... RESULT: ok`。


## runtime 句柄表（rt_new / rt_int / rt_text）去 C 导出（task-17 收口，2026-12-26；合并 main 12f24e3）

### 合并范围
- 基线：main `12f24e3`（合并 team/shos OS、team/selfhost IO、team/shrt 的
  `vl$runtime_init`/`vl$arena_alloc`；导出仍为 3 个 `vela_llvm_rt_*` + 12 raw async = 15）。
  team/shrt-rest 在 `56204a9` 上已完成 rt 句柄表迁移（`761c892`：runtime.c 1450→991 行，
  导出 17→14，容量 NODE_MAX 176128）；本轮把 main `12f24e3` 合入 team/shrt-rest，
  两族生成 helper 与容量提升同树保留，最终 C 运行时只导出 async/Promise 12 个 raw 符号。
- 冲突仅 `compiler/src/llvm_backend.vel`、`runtime/vela_llvm_runtime.c`、`docs/*`、
  `tests/golden/digests.txt` 与 seed 二进制；`compiler/src/state.vel` 与其它容量数组由
  ours 自动保留（main 未改）。后端合并结果（`llvm_backend.vel` 最终 12,859 行 /
  623,058 字节）：LG/ll_zero **174 字段**（139 公共 + 5 arena + 30 rt；`f_memset` 为两族
  共用的同一字段/同一 UCRT `memset` 声明，`g_arena_*`/`f_atol`/`f_valloc` 与
  `g_rt_*`/`f_rt_*` 并存），`ll_declare_rt` 同时声明 arena 与 rt 两族（含
  `vl$runtime_init`/`vl$arena_alloc`/`vl$rt_*`、UCRT `realloc/memset/memchr/_errno/
  ferror/feof`、Win32 `TlsAlloc/TlsGetValue/TlsSetValue`），`ll_program` 顺序为
  `ll_intern_globals` → `ll_host_globals` → `ll_arena_globals` → `ll_rt_globals`，
  helper 发射顺序 `ll_emit_host_helpers` → `ll_emit_os_helpers` → `ll_emit_io_helpers`
  → `ll_emit_arena_helpers` → `ll_emit_rt_helpers`。`ll_call_expr` 不需 rt 重定向。
- 删除 `runtime/vela_llvm_runtime.c` 末尾整段 rt 句柄表（470 行）：3 个导出
  `vela_llvm_rt_new`/`vela_llvm_rt_int`/`vela_llvm_rt_text` 与 8 个 static helper
  （`vela_rt_map_errno`、未被调用的 `vela_rt_set_errno`、`vela_rt_pack`、`vela_rt_find`、
  `vela_rt_alloc_slot`、`vela_rt_retire`、`vela_rt_buf_reserve`、`vela_rt_copy_str`），
  连同 `VelaRtSlot`、`vela_rt_tab`/`vela_rt_free`/计数、`SRWLOCK`、`__declspec(thread)`
  错误字与 `<errno.h>`；无 wrapper、无兼容符号。合并后
  `runtime/vela_llvm_runtime.c` **1415→959 行 / 50,806→36,613 字节**
  （main 已删 arena 两导出，本切片再删 rt 表；只剩 async/Promise 执行器），
  `runtime/vela_runtime.h` 取 main 的 **956 行 / 39,074 字节**不变（main 已清 arena +
  host/file 旧 static；剩余字符串/persist helper 属旧 C 语义/shim 依赖，未扩清理），
  `runtime/vela_llvm_shim.c/.h` 3787 行不变。`B_RT_NEW/B_RT_INT/B_RT_TEXT` 调用点与
  ABI 形状未变。
- LLVM 后端每模块生成 internal helpers（`ll_emit_rt_helpers`，13 个函数）：
  `vl$rt_new(op,a,b,s)->i64`、`vl$rt_int(op,h,a,b,s)->i64`、
  `vl$rt_text(ptr sret dst,op,h,a,b,s)`（沿用旧调用形状，sret 保留），以及
  `vl$rt_map_errno`、`vl$rt_pack`、`vl$rt_find`、`vl$rt_alloc_slot`、`vl$rt_retire`、
  `vl$rt_buf_reserve`、`vl$rt_copy_str`、`vl$rt_ready`、`vl$rt_err_get`、`vl$rt_err_set`。
  `ll_rt_globals` 生成私有零初始化 globals
  `vela.rt.{tab,n,cap,gen,inited,free,nfree,freecap,lock,tls,fb}`；arena 的
  `vl$runtime_init`/`vl$arena_alloc`（`vela.arena.bss`/`vela.arena.state`）、IO 的
  `vl$read_text/...`、OS 的 `vl$os_*` 全部照 main 保留。
- 语义保持：slot 记录 `{i64 gen, kind, alive, eof, mode, ptr data, i64 len, cap,
  ptr fp}`（72 字节）；表初始 64 槽，realloc 倍增；空闲列表初始 32 项、realloc 倍增、
  LIFO；handle=`((idx+1)<<32)|generation`，32-bit generation 回绕跳过 0；释放/重复释放/
  stale/0/-1 句柄安全拒绝（op 1/2/5/13 返回 -1，其他返回 0，错误字 4）。锁是一个零初始化
  i64 global 充当 SRWLOCK，全部表/资源访问在 `AcquireSRWLockExclusive`/
  `ReleaseSRWLockExclusive` 之间，所有出口（含错误）都释放。错误字为线程局部：
  `vl$rt_ready` 在锁内首次调用时把 generation 置 1 并 `TlsAlloc`，索引存为 index+1 于
  `vela.rt.tls`，`vl$rt_err_get/set` 用 `TlsGetValue/TlsSetValue`；`TlsAlloc` 失败或
  索引未取到时退回进程级 `vela.rt.fb`（仅极端失败下退化为非 TLS）。
- 操作/错误码逐项保持：`rt_new` op1 分配字节缓冲（a>0 容量 a）、op2 打开文件
  （mode 0/1/2 = read/write/append；非法 mode、空路径或含 NUL 路径→5；缺失/权限→1/2，
  其他→3；分配失败→6）；`rt_int` ops 1..17（len/cap/append byte/append text/get/set/
  truncate/clear/reserve/clone/release/overwrite/write/flush/close/eof/last_error）与
  `rt_text` ops 1..3（whole/slice/read chunk）；越界/OOM 错误码、clone 先快照 src data/len
  再分配（表 realloc 后不悬挂）、release 对 buffer `free`/对 file `fclose` 并清零
  data/fp、close 后 eof 与后续读等与旧 C 相同；op 17 读 last_error 不查句柄、不清错误字。
- 外部调用仅：UCRT `malloc/realloc/free/memcpy/memset/memchr`；
  `fopen/fread/fwrite/fflush/fclose/ferror/feof`；`_errno`；Win32
  `TlsAlloc/TlsGetValue/TlsSetValue`（arena 另有 main 的 `getenv/atol/VirtualAlloc`）。
  `rt_copy_str` 的拷贝用 `malloc` 进程级内存（旧 C 用 header 的 `vela_persist_alloc`；
  与 IO 迁移的 `read_text` 同一取舍：生命周期同为进程级、不再受 `VELA_PERSIST_MB` 限制；
  分配失败退出 2 而非 persist arena 的 panic 文本）。

### 容量（合并后仍用 NODE_MAX 176,128；第二 node bank 搬到 arena 尾部）
- main `12f24e3` 沿用 parked 布局（NODE_MAX 147,456、nd 1,474,560、lit/sty 148,480、
  MEM_LIBROOT 1,580,000、token 393,216/tk 2,359,296/tkf+flt 393,216）。合入本切片后端
  源码后 linked compiler 实测 **154,481 nodes / 287,223 tokens**，越过旧 NODE_MAX
  147,456，故保留 team/shrt-rest 的容量提升：`NODE_MAX()` 147,456→176,128；
  `nd: Array[int, 1474560]`→`Array[int, 1761280]`（345 处/10 文件）；
  `lit/sty: Array[int, 148480]`→`Array[int, 177152]`（73 处，`llvm_backend.vel`）。
  余量 21,647 nodes / 105,993 tokens；token 池、`tk`、`tkf/flt` 未动。
- 第二 node bank 从低地址区移到 arena 尾部空闲区：`MEM_NT2=3,309,568`，45,056 条 ×
  8 words = 360,448 words，占 `3,309,568..3,670,016`，位于 `MEM_LPARENT`
  （3,300,000，8192 words，止 3,308,192）与 `MEM_FT`（3,670,016）之间；第一 bank 仍
  `MEM_NT=1,600,000..2,648,576`；`MEM_LIBROOT` 1,580,000、`PKG_OPT` 1,595,000 不变。
  `nt_get/nt_put` 仅依赖 `NODE_FIRST/NODE_MAX/MEM_NT2`；已 grep 核对 3.0–3.74M 无其它
  常量占用该区间。

### 合并引导（无兼容导出；最终只提交一个种子）
- 阶段 M0：合并源码（arena + OS + IO + rt 生成 helper 全在）由**合并前的本分支编译器**
  编译、并链接**合并前的 runtime 对象**（含 arena 导出、无 rt 导出；仅为 M0 自身旧 backend
  低降 arena 调用）→ 7,592,448 字节，sha256
  `FAAA8151EDC81857E8613F5C88A376EA824ECEBD2DD71B53781D68299596CB89`。
- 合并后的干净 runtime 对象（仅 12 个 async raw 导出，arena/rt/IO/OS 全无 C 导出）重编
  `runtime/vela_llvm_runtime.c` 后，用 M0 编译同一份合并源码 → 阶段 M 编译器
  7,593,984 字节，sha256
  `1F59A1A4BB76129B5629AFFC2E48CAEAFBAD118C42636F7DC03CED7976647F82`；
  M0 与 M 对 linked compiler 的 IR **48,758,061 字节逐字节一致**，sha256
  `82A8BE6098C6BC4AD90A7B2851244122C917A9B63AF6B8DBDF56C967CE9C4447`。
- 以 M 为种子在仓库树上跑 `tools/build.ps1 -RegenerateSeed`：`RESULT: ok`，LLVM IR fixpoint **48,758,119 字节 identical**（`LLVM IR fixpoint (48758119 bytes identical)`、`regenerated native bootstrap seed (2462344 bytes)`），`tools/check-repository.ps1` 随后复核
  最终 `compiler/bootstrap/vela-seed.exe.gz` **2,462,344 字节**，sha256
  `2F1050FBB183B938170C6AB0792999B50B262C69AC03AAE1E81E4AAB6CF64E25`；inflate 后 `build/vela.exe` 7,593,984 字节，sha256
  `E2C3E1E203EB63E26B9DC4BB69D8339A0723883B62D6AAEDBB6E8E3C7C84718A`。提交树无临时符号、无临时 runtime C、无兼容包装。

### 导出计数（`llvm-nm --defined-only --extern-only build\vela_llvm_runtime.obj`，仅 `vela_*`）
- 合并前（main `12f24e3`）：`vela_llvm_*` 3（rt_new, rt_int, rt_text）+ raw `vela_*` 12
  （async/Promise）= **15**；另有 8 个文件级 static `vela_rt_*` helper（不计导出）。
- 合并后：`vela_llvm_*` **0** + raw `vela_*` **12** = **12**：
  async_set_file, promise_new, promise_fulfill, async_start, task_ctl, future_await,
  async_fail, then, map, flat_map, recover, block_on。
  删除 3 个导出（rt_new/rt_int/rt_text）与 8 个 static helper；main 已删的
  `vela_llvm_runtime_init`/`vela_llvm_arena_alloc` 保持不导出。
- 对象里其它 T 符号是 runtime.h 带入的 UCRT 内联 helper（`fprintf`/`snprintf` 等），
  与 base 相同、不属于 `vela_*` 导出。

### 构建/测试证据
- 合并源码：`build\vela.exe count/nodes build\compiler.vel` = 287,223 tokens / 154,481
  nodes；`check` 通过；M 链接干净 runtime 对象成功（无 arena/rt 未定义符号）。
- 定向（最终编译器 + 干净 runtime）：`owned_text`、`io_file`、`collections_grow`、
  `runtime_handle_growth`、`accepted`（5 checks）、`selfhost_fixpoint` 全部
  `passed, 0 failed`（详见下）。
- 完整套件：`tests/run.ps1 -UpdateDigests -Quiet` → **460 passed / 0 failed（460 checks，868 captures）**，含
  `selfhost_fixpoint (generation 2 reproduces the LLVM IR byte for byte)`、
  `runtime_handle_growth`、`owned_text`、`io_file`、`collections_grow`、全部 panic 与
  async/thread/sync 用例；digest 锁按合并后编译器源重录（相对 main 共 32 行：16 组 lex/parse，vm、check、dump、eval、parser、resolve、vm_main、vm_state）。
- IR 探针（`emit-llvm`）：`vela_llvm_arena_alloc`/`vela_llvm_runtime_init`/
  `vela_llvm_rt_*`/`vela_llvm_read_text`/`vela_llvm_write_text`/`vela_llvm_run_command`/
  `vela_llvm_file_remove`/`vela_llvm_file_rename`/`vela_thread_*`/`vela_lock_*`/
  `vela_cond_*`/`vela_cpu_count` 全部 0 次；`vl$arena_alloc`/`vela.arena.bss`、
  `vl$read_text`、`vl$os_*`、`vl$rt_*` 对应生成 helper 均在（M0 vs M 逐字节相同）。
- `tools/check-repository.ps1`：ok（1017 tracked files, limit 5 MB, no generated or non-language artifacts）。

### 语义边界与剩余债
- C 运行时现仅导出 12 个 async/Promise raw `vela_*`；`vela_runtime.h`（956 行）中的
  static 语义 helper 与 `vela_llvm_shim.c/.h`（3787 行）仍在；种子仍是预编译二进制；
  PowerShell/LLVM/MSVC 工具链仍在；**不是完整自举**。
- 生成的 rt helper 每模块发射（未引用时多数被 O2 DCE，实测编译开销噪声级）；rt 状态是
  每模块私有 globals，而 C 旧表是进程全局——当前单模块编译/链接等价；未来预编译分包
  共享活动句柄需重新提升为进程级共享对象。
- TLS 索引按进程生命周期分配一次、不释放（旧 `__declspec(thread)` 由 CRT 管理）；只有
  `TlsAlloc` 失败会退回进程级错误字，正常路径线程隔离。
- `rt_copy_str` 改 `malloc` 的差异仅在分配失败（exit 2）与 `VELA_PERSIST_MB` 配额
  （不再计入）；`rt_new` 文件打开仍用 UCRT `fopen` ANSI 字节路径，与旧 C 相同。
- 合并冲突由手工重建解决（main 的 arena/IO/OS helper 与本切片的 rt helper/容量共用
  `f_memset` 字段与同一个 `memset` 声明）；`llvm_backend.vel` 的 LG 字段/声明/发射 hook
  是两族唯一交汇处，无重复声明或漏调用。

### 合并 main 3e3971b（rt 句柄表生成 helper）之后的最终 async 状态（team/shasync）

- 合并 main `3e3971b`（team/shrt-rest：`vela_llvm_rt_new`/`rt_int`/`rt_text` 三个导出与
  8 个 `vela_rt_*` static helper 改为 LLVM 生成 `vl$rt_new`/`vl$rt_int`/`vl$rt_text` 与
  表 helpers（`ll_emit_rt_helpers`/`ll_rt_globals`，rt 状态 `vela.rt.*`；LG +30 字段 →
  main 174 字段）；`runtime/vela_llvm_runtime.c` 959 行、`vela_runtime.h` 956 行）之上，
  本分支的 async 前端生成码与 6 个 extern `vl$async_*` globals 仍并存：`LG` **189 字段**
  / `ll_zero` 189 参数（main 174 + 本分支 15 async），`ll_declare_rt` 声明
  arena/IO/OS/rt 与 async 族，`ll_program` 依次 `ll_async_globals` →
  `ll_arena_globals` → `ll_rt_globals`，并调用 `ll_emit_os_helpers` →
  `ll_emit_io_helpers` → `ll_emit_arena_helpers` → `ll_emit_rt_helpers` →
  `ll_emit_async_helpers`。`runtime/vela_llvm_runtime.c` 合并后 **856 行**（main 的 rt
  表块删除 + 本分支 async 8 导出/旧实现删除），`runtime/vela_runtime.h` 956 行、
  `vela_llvm_shim.c/.h` 3100+751=**3851** 行、`compiler/src/llvm_backend.vel` 13623 行。
  容量沿用同一个 shrt2 raised layout（176128 / nd 1761280 / lit,sty 177152 / MEM_NT2
  3309568..3670016 / MEM_LIBROOT 1580000 / tokens 393216 + tk 2359296）；合并源实测
  **158,244 nodes / 293,988 tokens**（NODE_MAX 余 17,884、token 余 99,228）。
- 导出面（`llvm-nm --defined-only --extern-only build\vela_llvm_runtime.obj`）：
  **0 个 `vela_llvm_*` + 4 个 raw `vela_*` = 4**，且这 4 个都是 async/Promise：
  `vela_block_on`、`vela_future_await`、`vela_promise_fulfill`、`vela_task_ctl`。
  （`vela_promise_fulfill` 是任务结构化完成钩子；`vela_task_ctl` 的 op 0..4 为
  cancel/group_new/group_adopt/group_cancel/group_wait；await/block_on 驱动 FIFO 队列。）
  async 的 8 个前端导出（async_set_file、promise_new、async_start、async_fail、then、
  map、flat_map、recover）仍是 LLVM 生成 `vl$async_*`/`vl$then` 等 internal helper，无
  wrapper/兼容导出；rt 表 3 个导出改为 `vl$rt_*`（main 的 shrt-rest）。**不是零 async
  C 导出**：等待/完成半边、取消级联与 TaskGroup 记账仍在 C。
- 引导（staged，无临时符号入库）：当前种子（12f24e3 + async + 176128 的 stage2，
  2,449,203 字节）编 3e3971b 合并源时其生成的程序仍调用旧 `vela_llvm_rt_*`，故先用
  12f24e3 的 runtime.c（含 rt 导出；不入库）完成过渡构建，预期 IR mismatch：
  bootstrap 49,056,856 vs stage2 49,139,526；把 stage2 包成 interim seed（2,478,816
  字节）、恢复合并后的干净 runtime（0 `vela_llvm_*`、4 raw async + extern globals），
  `tools/build.ps1 -RegenerateSeed` → **RESULT: ok，LLVM IR fixpoint 49,139,526 字节
  逐字节一致**，最终 seed **2,479,391 字节**（sha256
  `20212C0CAA9FB8351633D0EF96F556B025C1E153F77F20EEEE636DFEA8755D99`），
  `build/vela.exe` 7,645,696 字节（sha256
  `A828CCE995D0958F88AF99678BB0271038CAF654B7F156650429611F1B8C4B44`）；提交树无
  临时 runtime / 临时导出 / 旧 `BOOTSTRAP`。
- 测试：`tests/run.ps1 -UpdateDigests -Filter async` → async 12/12；完整套件
  **460 passed / 0 failed（460 checks，868 captures）**，含
  `selfhost_fixpoint (generation 2 reproduces the LLVM IR byte for byte)`；
  `tools/check-repository.ps1`：`1017 tracked files, limit 5 MB ... RESULT: ok`。

## 最终 async/Promise 执行器去 C 导出：C 运行时导出面清零（team/shasync2，2026-12-26）

### 迁移范围与语义
- 在 main `754d8e7`（team/shasync）之上，`runtime/vela_llvm_runtime.c` 只剩 4 个
  async/Promise raw 导出：`vela_promise_fulfill`、`vela_future_await`、`vela_block_on`、
  `vela_task_ctl`（`llvm-nm --defined-only --extern-only build\vela_llvm_runtime.obj`
  实测；`vela_llvm_*` 为 0）。本轮把这 4 个符号连同它们共享的整个等待/完成半边迁入
  LLVM 后端生成的 internal helper，无 C 导出、无 wrapper 改名、无兼容符号。
- `ll_emit_async_helpers` 现在发射完整执行器：原前端 8 个 helper，加上
  `vl$async_notify`、`vl$async_fulfill`、`vl$promise_fulfill`、`vl$async_reject`、
  `vl$async_cancelled_error`、`vl$async_task_cancel_error`、`vl$async_groups_pending`、
  `vl$async_group_cancel`、`vl$async_cancel_promise`、`vl$async_group_child_done`、
  `vl$async_group_new`、`vl$async_group_adopt`、`vl$async_adopt`、
  `vl$async_run_observer`、`vl$async_run_job`、`vl$async_drain_one`、
  `vl$async_task_complete`、`vl$async_group_wait`、`vl$async_raise_if_cancelled`、
  `vl$future_await`、`vl$block_on`、`vl$task_ctl`（全部为模块 internal）。
- 语义逐条保持：Promise 单次结算/多观察者共享、handler 只入 FIFO 队列绝不在结算点
  内联、`flat_map` 回调返回 Future 的 adopt、派生 Future 被取消/已结算后的跳过、
  job runner 的 `_setjmp` frame（active frame/depth/prev/pending word 33）、queued
  取消立即拒绝且 START job 跳过 body、running 取消在 await/group_wait/完成点观察并
  递归级联子任务与自有 group、TaskGroup 首错不覆盖/自动取消兄弟/父任务正常或失败
  都先等完自有 group、`Error` 的 `kind/line/msg/len` 布局、`block_on` 重入/空队列/
  根拒绝 fatal 与 `await`/`group_wait` 空队列 raise 的文本/退出码。
- 6 个调度器 globals（`vl$async_job_head/tail/frame/dept/file/task`）改由
  `ll_async_globals` 用 `vshim_global_zero_buf` 生成为模块私有（原 external 只为 C 半边
  extern 引用；C 半边删除后不再需要外部链接）。
- 只读外部边界只剩 UCRT `_setjmp`/`longjmp`、`calloc`/`malloc`/`free`/`memcpy`/
  `strlen` 与既有的生成文本/exit helper。`runtime/vela_llvm_runtime.c` **856→46 行**，
  仅迁移说明注释；对象只含 COFF 元数据（`@comp.id`/`@feat.00`/`@vol.md`），
  `llvm-nm --defined-only --extern-only` 输出 0 行。`runtime/vela_runtime.h` 经合并
  main `25eabdb` 后为 **37 行 / 1,279 字节**（仅 `vela_str` ABI 与 `vela_str_lit`；
  见下节）；`vela_llvm_shim.c/.h` 3100+751→3153+762=**3915 行**；
  `llvm_backend.vel` 15736 行、LG **214** 字段（189→214，`ll_zero` 214 参数）。
- **`_setjmp` ABI 实测与隔离（最小 UCRT 边界）**：x64 MSVC 的 `setjmp` 宏展开为
  `_setjmp`，其导出别名是 `__intrinsic_setjmp`；反汇编（`cl /O2` 探针与
  `libvcruntime:setjmp.obj`/`longjmp.obj`）显示它把 **RDX（隐藏第二参数=调用者 RSP）**
  写入 `jmp_buf` 的 `Frame` 字（offset 0），并把 `rsp+8` 写入 Rsp 字段、返回地址写入
  Rip。cl 在每个调用点发 `mov rdx, rsp`（`setjmp.h` 的一参原型隐藏了这个 x64 约定）。
  只传 `jmp_buf` 会让 RDX 成为垃圾，`__longjmp_internal` 的 unwind 路径以 `Frame`
  作目标帧，实测在 ntdll 崩为 `0xC0000028 STATUS_BAD_STACK` /
  `0xC00000FF STATUS_BAD_FUNCTION_TABLE`。修复：生成 `vl$async_run_job` 用
  `llvm.stacksave.p0` 取当前 RSP（Win64 固定栈帧下等于 cl 的 `rdx=rsp`）作为
  `_setjmp` 第二参数；`_setjmp` 声明带 `returns_twice`（新增 shim
  `vshim_fn_set_returns_twice`），frame 用新增 `vshim_type_array(i64,34)` 生成 16 字节
  对齐的 `[34 x i64]` entry alloca（256 字节 UCRT jmp_buf + prev@256 + pending@264）。
  `longjmp` 仍是 UCRT 导出；没有 C setjmp/longjmp wrapper，也没有新导出。
- 顺带修正：原 C 半边有 5 条错误消息的硬编码长度与字符串真实长度不符
  （`group_wait needs a TaskGroup` 28 实为 30；`await` 空队列 77 实为 71；
  `block_on` 重入 57 实为 58；`block_on` 空队列 77 实为 74；flat_map 回调 40 实为 41），
  会截断或越界读字面量；生成 helper 用真实字节长度（两条长 TaskGroup 消息仍用
  `strlen`，与原 C 一致）。既有测试不覆盖这 5 条路径，新消息与解释器完整文本对齐。
- shim 声明生成器 `tools/gen-shim-decls.ps1` 仍按 FFI 之前的风格输出 `extern c def`，
  与 HEAD 的 `unsafe extern c def` 已漂移（基线 `-Check` 即失败）；本轮把生成器补回
  `unsafe` 前缀并重新生成 `compiler/src/llvm_shim.vel`（102 declarations，`-Check` 通过）。

### 引导（staged，无临时符号入库）
- 用旧种子（main `754d8e7` 的 `build/vela.exe`）编译新后端源码，得到新后端编译器
  `build/compiler.exe`（首次链接当时仍含旧 4 导出的 runtime 对象），先用它跑
  async 用例验证新执行器；随后把 `runtime/vela_llvm_runtime.c` 清空、重编干净
  runtime 对象（0 导出），再用新后端编译器复测 async 六例/探针全部通过。
- 把该新后端 `compiler.exe` 压成 interim seed（2,511,261 字节，sha256
  `79B8C9446107353304D91994CC6A2CD18E570274BD4D636A51A0C594A9CFF850`，不入库）；
  `tools/build.ps1 -RegenerateSeed` 用它引导：**RESULT: ok**，LLVM IR fixpoint
  **50,000,877 字节逐字节一致**；分支阶段入库 seed **2,511,160 字节**（sha256
  `ADB98146BB6FE0361223C54787AB34A8E2F3436095378B67B669957D5DFBE9D0`），
  `build/vela.exe` **7,774,720 字节**（sha256
  `178CAA36F3E7DD079D77A55996A1713C60DB8335AC410A6419FB4CB9D107E2D7`）；
  合并 main `25eabdb`（runtime.h 精简）后按下面小节重打包为最终 **2,511,189 字节**。
  以最终入库 seed 再做一次完整 `-RegenerateSeed` 构建仍 `RESULT: ok`、fixpoint
  50,000,877 一致、regenerated seed 仍 2,511,160 字节。提交树无临时 runtime /
  临时导出 / 兼容包装 / BOOTSTRAP。
- 改前基线重建（`754d8e7` 无改动）：fixpoint 49,139,527 字节（旧文 49,139,526 的 1 字节
  记录差异不影响比较）；`llvm-nm` 实测 `T vela_block_on`、`T vela_future_await`、
  `T vela_promise_fulfill`、`T vela_task_ctl`，以及 `U _setjmp`、`U longjmp`。

### 导出计数（`llvm-nm --defined-only --extern-only build\vela_llvm_runtime.obj`）
- 之前：`vela_llvm_*` 0 + raw `vela_*` 4（`vela_block_on`、`vela_future_await`、
  `vela_promise_fulfill`、`vela_task_ctl`）= **4**。
- 之后：`vela_llvm_*` **0** + raw `vela_*` **0** = **0**（命令输出 0 行；obj 的
  `llvm-nm` 全部符号只有 3 个 `a` 级 COFF 元数据 `@comp.id`/`@feat.00`/`@vol.md`）。
- 生成 IR 探针（`build\vela.exe emit-llvm` on `async_group`）：旧 4 个符号出现 0 次；
  `vl$promise_fulfill`/`vl$future_await`/`vl$block_on`/`vl$task_ctl` 与 `vl$async_*`
  都在生成模块中（internal；O2 后多数内联/DCE 进调用点）。最终 `build/vela.exe` 是
  stripped 可执行文件（`llvm-nm` 无符号表）；旧 4 个符号已不被生成代码引用或链接。

### 构建/测试证据
- 容量实测（`build/vela.exe count build/compiler.vel` 与 `nodes` 行数）：**169,188 nodes /
  312,788 tokens**；NODE_MAX 176,128（余 6,940）、token 池 393,216（余 80,428）、
  nd 1,761,280、lit/sty 177,152、MEM_NT2 3,309,568..3,670,016、MEM_LIBROOT 1,580,000
  均沿用 shrt2 raised layout；**本轮没有再抬容量，未改任何容量常量或节点池布局**。
- 定向：`async_await`、`async_block_on`、`async_cancel`、`async_closure`、`async_group`、
  `examples/async_pipeline` 六例编译+运行，stdout 与 `tests/golden/*.out` 逐字节一致
  （覆盖 fail->`longjmp`->结构化完成、取消级联、TaskGroup 首错/自动取消/父任务等待、
  多观察者/闭包/FIFO handler 顺序）。临时 probe 另测 success-only 任务与 fail/recover
  （`rec 2`，kind 0 line 2）；probe 未入库。设置 `_setjmp` 第二参数前，这些用例在
  `longjmp` 路径以 `0xC0000028`/`0xC00000FF` 崩溃；修复后全部通过。
- 完整套件：`tests/run.ps1 -UpdateDigests` → **460 passed / 0 failed（460 checks，868
  captures）**，含 `selfhost_fixpoint (generation 2 reproduces the LLVM IR byte for
  byte)`、全部 async/thread/sync 用例；digest 锁按合并后编译器源重录。
- `tools/check-repository.ps1`：`1017 tracked files, limit 5 MB ... RESULT: ok`。
- **仍未完成（诚实边界）**：`vela_runtime.h` 已清到 37 行，只剩 shim 的
  `vela_str` ABI 与 `vela_str_lit`；`vela_llvm_shim.c/.h` 3915 行 LLVM-C/CRT C 边界仍在；
  种子仍是预编译二进制；PowerShell/LLVM/MSVC 工具链仍在。**零 C 运行时导出不等于
  完整自举、最小 seed 或完整内存模型**；async 方法/async lambda/M:N/Send-Sync/
  超时取消/GC 等语言与运行时缺口见 `ASYNC_MODEL.zh-CN.md` 第 6 节，未因本轮改变。

### 合并 main 25eabdb：runtime header 死 static 清理与 repo-local scratch（2026-12-28）
- main `25eabdb`（2026-12-26）对 `runtime/vela_runtime.h` 做了去注释后的 C 可达性
  审计：80 个 static helper 中仅 `vela_str_lit` 被 `vela_llvm_shim.c` 两处调用
  （`vela_str` 的 data/len 由 shim 直接读字段）；其余 79 个（checked arithmetic/
  arena/persist/intern/unescape/print/emit/旧 IO/旧 thread/lock/cond）全部无 C
  调用者，删除后 **956→37 行 / 39,074→1,279 字节**；`vela_llvm_runtime.c` 显式补
  stdio/stdlib/string 头；旧 `runtime.c` 的 856 行被 shasync2 的 46 行空迁移说明
  取代，因此合并后 runtime.h **37 行**、runtime.c **46 行**。
- 合并后重新构建（`tools/build.ps1 -Quiet`，seed 2,511,160）：**RESULT: ok**，
  **LLVM IR fixpoint 50,000,877 bytes identical**；`runtime.obj` 为 537 字节空对象，
  `llvm-nm --defined-only --extern-only` 输出 0 行；head 仍为 0 `vela_llvm_*` +
  0 raw `vela_*` 导出。
- 合并后 `tools/build.ps1 -Quiet -RegenerateSeed` → **RESULT: ok**，fixpoint
  **50,000,877 bytes identical**；重打包最终 seed **2,511,189 字节**，sha256
  `07A4AFDF88513E7757EB254916F77D92033DE2B6AE1C77746E4CDFD05E3CDC74`；
  `build/vela.exe` **7,774,720 字节**，sha256
  `319E701FD788A8C2C78B9EA2DC51C351725AE4A2544AB7D2F58BDED1121196DE`。
  合并树完整 `tests/run.ps1 -Quiet`：**460 passed / 0 failed（460 checks，868
  captures）**，含 `selfhost_fixpoint`；`tools/gen-shim-decls.ps1 -Check` 通过
  （102 declarations）；`tools/check-repository.ps1` → **RESULT: ok**（1017 tracked
  files, limit 5 MB）。
- **构建脚本修复**：编译器 `build_scratch` 把 `.obj/.ll` 写到
  `$TEMP\vela-build\<flat>.obj`；当系统清理了 `%TEMP%\vela-build`，或原生 LLVM
  对象写入系统 Temp 返回 permission denied 时，`build.ps1`/`tests/run.ps1` 会在
  临时对象写入阶段失败。现在两个脚本都显式创建并把 `TEMP`/`TMP` 指向仓内 ignored
  目录：`build/tmp` 与 `tests/.work/tmp`（`-RegenerateSeed` 亦同）。已验证在
  system `%TEMP%` 无 `vela-build` 时能从零构建成功、fixpoint 保持一致。
- `vela_llvm_shim.c/.h`（3915 行）、预编译 seed（2.51MB）与 PowerShell/LLVM/MSVC
  工具链是本轮之后仅剩的自举债；它们不再是任何 Vela 运行时语义或 C 运行时导出。

### 删除 runtime C 文件、C++ benchmark 源与 runtime object 链接（2026-12-28）
- 用户指出“自举完还留其他语言文件和注释”后，把最后两个已无语义的 C runtime
  文件也物理删除：`runtime/vela_runtime.h`（37 行 / 1,279 字节，仅 `vela_str`
  ABI + `vela_str_lit`）与 `runtime/vela_llvm_runtime.c`（46 行纯注释空占位）。
  `runtime/` 现在只剩 LLVM-C ABI 薄边界 `vela_llvm_shim.c/.h`（3162+763 =
  **3925 行**）；`vela_str` 二字段布局移入 `vela_llvm_shim.h`，`vela_str_lit`
  移入 `vela_llvm_shim.c` 的 `static inline`，shim 不再 include 已删头。
- `compiler/src/driver.vel` 删除 `find_llvm_rt` 与 `link_llvm` 的 runtime object
  参数/存在性要求，链接行不再传 `vela_llvm_runtime.obj`；Windows 链接显式加
  `libcmt.lib`（此前靠 MSVC 编译的 runtime object 携带 default-lib 指令）。
  `tools/build.ps1` 只编译 `vela_llvm_shim.c`，不再生成 runtime object；最终树
  的 build 运行后 `build/vela_llvm_runtime.obj` 不存在。
- 重新引导（staged，不把临时 C 对象入库）：旧 seed 的 driver 仍要求 runtime
  object，先用 MSVC `cl` 在 `build/` 编一个空占位 obj（未 tracked）让旧 seed
  产出新 driver 的 stage2；新 stage2 验证可独立 build 普通程序（无 runtime
  obj，链接行 `libcmt.lib user32.lib gdi32.lib winmm.lib ws2_32.lib`）；把
  stage2 包成 interim seed 后 `tools/build.ps1 -RegenerateSeed` → **RESULT: ok**，
  **LLVM IR fixpoint 49,987,412 bytes identical**，最终 seed **2,510,943 字节**
  （sha256 `48CD060BE327FB574914DE666B6E89B121A6BE10A9D7E1EBBBF3A6056E3E6D8C`），
  `build/vela.exe` **7,773,696 字节**（sha256
  `8A878ED69E71DF8DBFA1F28B8333F3275A0ED9D928A5AC0F3C05B60722A37DDC`）；
  最终树无 runtime object、无临时 C/runtime 源入库。
- 同时删除其他语言源：`benches/matmul.cpp`、`benches/sieve.cpp` 两个
  C++ 对照源，以及 `benches/run.ps1`、`benches/analyze-results.ps1` 两个
  旧对照脚本；`benches/run_bench.vel` 的 `build_cpp`/C++ 采样/报告分支同步
  删除，Vela-only benchmark harness 已由新编译器编译通过。历史 C++ 对照数字
  只保留在 `benches/results/` 和性能文档中，注明为旧提交数据。
- 清理 `compiler/src/{checker,driver,interpreter,llvm_backend}.vel`、
  `library/std/src/fs/mod.vel`、shim 注释里对已删 `runtime.c`/`runtime.h`/
  `vela_llvm_runtime.obj` 的过期引用；仍剩的 C 源只有 LLVM-C shim
  （不可避免的 libLLVM 指针 ABI 绑定），构建/测试入口仍是 5 个 PowerShell
  工具脚本 + 固定版本 LLVM/MSVC 工具链，不是零 C/零脚本。
- **最终验证**：删除 runtime 文件、C++ benchmark 源并清理旧注释后运行完整
  `tests/run.ps1 -Quiet`，初跑 454/460：6 个失败全部是 `vm`/`check`/`eval`/
  `vm_main` 的 lex/parse digest 锁因源文件注释变化而改变，无语义失败。执行
  `tests/run.ps1 -UpdateDigests -Quiet` 重录 6 个 digest 行（`vm` lex/parse、
  `check` lex、`eval` lex、`vm_main` lex/parse），随后同一最终树全量
  **460 passed / 0 failed（460 checks，868 captures）**，含 `selfhost_fixpoint`；
  `tools/gen-shim-decls.ps1 -Check` 通过（102 declarations）；
  `tools/check-repository.ps1` → **RESULT: ok**（1017 tracked files, limit 5 MB）。
  最终 `runtime/` 仅 `vela_llvm_shim.c`/`vela_llvm_shim.h`；`git ls-files` 中无
  `runtime/vela_runtime.h`、`runtime/vela_llvm_runtime.c`、`benches/*.cpp`。

### task-32：LLVM-C shim 迁入 Vela，删除最后 C 源（2026-12-28）

- **删除**：`runtime/vela_llvm_shim.c`（3162 行 / 109,572 字节）、
  `runtime/vela_llvm_shim.h`（763 行 / 44,016 字节），合计 **3925 行 /
  153,588 字节**，`runtime/` 目录随之消失；`tools/gen-shim-decls.ps1`
  （246 行 / 12,474 字节）一并删除——不再有 C 头到 Vela 的声明生成器。
  仓库当前 `git ls-files` 无 `.c`/`.h` 源（bootstrap seed 除外，它是压缩的
  原生可执行文件）。
- **新 Vela shim**：`compiler/src/llvm_shim.vel`（3562 行 / 114,764 字节）：
  - 顶部一块 `unsafe extern c def` 声明实际调用的 LLVM-C 入口（X86 target
    初始化的五个导出函数与 90 余个 LLVM-C API）；不透明 handle、C 指针、
    `char **` 输出参数按 x86-64 Windows C ABI 以 `int`（64 位寄存器）承载，
    C `int`/枚举也以 `int` 传，`double` 用 `float`。这是文件头注明的 ABI 契约。
  - 原 91 个 `vshim_*` 导出全部保留，另增 `vshim_state_new()`。语义按原 C shim
    移植：`(module_id << 32) | slot` 句柄与 slot 0 的 module handle、kind 表
    （type/value/block/signature/args）、consume、跨 module/越界/空 handle
    校验及错误句子；模块/类型/签名/参数表/常量/全局/基本块/IR builder/
    cmp/cast/select/GEP/结构体 layout/调用/verify/O2 passes/object 输出；
    64 MiB 字节缓冲、最后错误回读、host triple、module IR 输出。
  - Vela 没有模块级可变变量，所以进程状态是一个堆上的 state 块，首参
    `sh: int` 显式穿过每个调用；后端 `LG` 尾部增加 `sh` 字段，
    `llvm_backend.vel` 的每个 `vshim_*` 调用点加 `lg.sh`，`ll_buf(lg, s)`
    多带 `lg` 以重置/填充字节缓冲。`vshim_buf_*` 仍保留原字节协议，
    `vshim_open`/`vshim_shutdown`/`vshim_module_close` 仍保留。
  - 明确不再保留的：C 侧仅供 C 调用者使用的 `str` 拼写（`vshim_module_open`、
    `vshim_last_error`、`vshim_host_triple`、`vshim_module_ir`、`vshim_fn_declare`、
    `vshim_fn_define`、`vshim_string_global`、`vshim_global_zero`、
    `vshim_global_ext`、`vshim_block_append`）——这些从未出现在 Vela 侧声明中，
    编译器只用 `_buf` 形式；也没有任何 C 调用者剩余。错误路径的 OOM 状态码在
    `vshim_buf_byte`/`vshim_module_ir_buf` 上统一记为 `VSHIM_ERR_TOO_LONG(7)`
    而非 `VSHIM_ERR_NO_MEMORY(8)`；正常/失败校验路径与 C shim 一致。
- **driver / build**：
  - `driver.vel` 的 `needs_shim`（在 IR 文本里搜 `vshim_`）改为
    `needs_llvm_c`（搜 `LLVMContextCreate`）；`find_shim_obj` 与
    `VELA_LLVM_SHIM` 删除；`link_llvm` 不再接收 shim object，只在程序调用
    LLVM-C 时把 `LLVM-C.lib` 加到链接行。普通程序仍不链接它。
  - `tools/build.ps1` 删除 `Invoke-Cl`、`cl` 编译 shim 对象与 vcvars 查找步骤
    （driver 运行 `lld-link` 时仍用 vcvars 的 LIB 路径找 `libcmt.lib`），
    不再检查 LLVM 头。`tools/check-repository.ps1` 的必需目录去掉 `runtime`。
  - **容量**：新 Vela shim 使 linked compiler 超过原 parked 容量。提升为
    `NODE_MAX 262144`、`nd 2621440`、`lit/sty 263168`、token 上限 `524288`、
    `tk 3145728`、`tkf/flt 524288`；MEM 布局相应上移：`MEM_FT 4358144`、
    `MEM_STB 4390912`、`MEM_SFLD 4397056`、`MEM_MET 4413440`、
    `MEM_SIZE 4429824`，所有 `Array[int, ...]` 签名/局部同步替换。
  - **引导过渡**（全部在 ignored `build/` 内，未入库）：先用原基线 seed 编译
    “仅提升容量”的旧源，得到 interim seed（capacity 构建 fixpoint
    49,987,422 一致）；再用它编译含 Vela shim 的新源。旧 driver 会把新 IR 里
    定义的 `vshim_*` 当作需要 shim object，因此链接 stage2 时在 `build/` 放一个
    **空占位 `vela_llvm_shim.obj`**（无符号，不属于 C shim 源码）；fixpoint 通过
    后用新编译器 `-RegenerateSeed` 重打最终 seed，删除占位 obj，再用最终 seed
    做一次从零干净构建。任何临时符号/兼容 C 包装都未入库。
- **验证**：
  - `tools/build.ps1 -Quiet`（最终 seed 干净重建，`build/vela_llvm_shim.obj`
    不存在）：`RESULT: ok`，LLVM IR fixpoint **51,027,175 字节逐字节一致**
    （基线 49,987,422 字节；新 IR 增大来自 Vela shim 自身代码进入编译器源）。
  - 最终 seed `compiler/bootstrap/vela-seed.exe.gz` **2,551,720 字节**，sha256
    `3BFE6FA37DB7EA5E4A70317A5DA47EAF98217B68A52FE402476E972E5ACAEF27`；
    干净重建的 `build/vela.exe` **7,907,840 字节**，sha256
    `1338CFE123E79D73527DD709CEF356741F10B0E636A5423CCE28267A19BE6F5D`。
  - **完整套件 460 passed / 0 failed（460 checks，868 captures）**，包含
    `selfhost_fixpoint (generation 2 reproduces the LLVM IR byte for byte)`。
    `compiler/src` 源变化后先跑 `tests/run.ps1 -UpdateDigests` 刷新摘要锁：
    只更新了 18 行 lexer/parser digest（`vela_lexer`、`vm` 的 lex+parse，
    `check`/`dump`/`eval`/`parser`/`resolve`/`vm_main`/`vm_state` 的 lex+parse），
    没有 `.out`/`.err` golden 变化。
  - `tools/check-repository.ps1` → **RESULT: ok**（1011 tracked files, limit 5 MB；
    唯一 tracked 二进制仍是原生 seed，`git ls-files` 里已无 `runtime/` 与
    `tools/gen-shim-decls.ps1`）。
  - **明确剩余边界**：libLLVM 的 `LLVM-C.lib`/`LLVM-C.dll` 与 UCRT/Win32 导入库
    仍是外部 ABI；`llvm_shim.vel` 里 90 余个 LLVM-C 入口与 X86 target 初始化是
    `unsafe extern c def`，其调用约定是 Windows x64（指针/`int` 同寄存器，故用
    `int` 承载），不是跨平台 ABI 层；shim 状态通过显式 `sh` 参数传递（单线程、
    每进程一个 shim state 的既有约束不变）；bootstrap seed 仍是预编译二进制；
    构建入口仍是 PowerShell + LLVM 工具链（不调用 C 编译器）。仓库无 C 源，
    但这不是“无外部 ABI、无 seed、无脚本”的完整自举。
