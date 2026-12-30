# Vela 标准库成熟度审计

状态：**审计与下一阶段清单，远未达成。** 这里按成熟通用语言的标准库要求检查当前
`library/std/src/`、编译器内建和运行时边界，不把演示程序或单个封装算作覆盖。

结论：当前标准库仍是原型级，远不是成熟标准库。本轮 task-21 用 move-only `token` 与共享 runtime 句柄表补齐了
拥有型可增长 UTF-8 `String`/`TextBuilder`、Codec 约束的泛型 `List[T]`/`Map[K,V]`、以及缓冲 `FileReader`/`FileWriter`
和可区分缺失/空的类型化文件 Result；这些在两台执行路径上均可用。但仍无自动 Drop、通用无编码堆容器/哈希 Map、
文件元数据或异步 IO。泛型/trait、迭代器协议、所有权前端、`Option`/`Result` 与 `?` 已合并；
网络有 IPv4 TCP/UDP、主机名首个 IPv4 解析、纯 Vela IPv4 文本严格解析/格式化
和 socket 收发超时的阻塞起步，
编码有 UTF-8/UTF-16/UTF-32/percent/URL-safe Base64、严格 UTF-8 标量游标与
BOM 自动识别解码；`bytes` 有仅编译路径可用的拥有型可增长 `Buffer`；
`str` 有惰性 split/lines 与泛型平衡 join，`text` 有严格 UTF-8 标量切片/迭代与 owned 文本，
`fmt` 有 `Display` 泛型格式化，`io` 有类型化内存/文件 Reader 与 Writer；
时间有 UTC 公历转换与严格 YYYY-MM-DDTHH:MM:SSZ 子集；同步已有真实互斥锁、条件变量和有界
word 通道；但线程安全类型、超时/取消、原子、其余时区、哈希、压缩、进程和通用容器仍缺失。

### 状态更新（main `6590f11`，2026-12-30；safe-refs 第二切片 + 缓存 + size 档 + 脚本源码减半）

本文件是 task-21 时期的标准库成熟度审计；以下更新当前基线，历史段落与数字保留：

- **P0 完全自举收口已完成**：C/C++ 跟踪源 0、`runtime/` 删除、C 运行时导出 0、
  构建/测试/检查逻辑在 Vela、唯一预编译 seed **1,767,303 字节**（SHA-256
  `DE0CFCD8C6CCA5795E78EEC64481C617B48C74407267211E2D5F3FD21D217D4D`；解压
  `build/vela.exe` 4,976,128 字节，SHA-256
  `D2DDA0D37EBD3BACDAA2E45DDFD20D692F87B934FE41CDEC17DB76A2627E57E5`）；完整
  测试 **570 passed / 0 failed（570 checks，1,010 captures，含 `selfhost_fixpoint`）**、
  fixpoint **54,736,467 bytes**、checkrepo ok（**1,281 tracked files**）。
  2d84e00 时为 462/0（870 captures）、51,378,068、1,056 tracked；
  `c79dbc7` 时为 546/0（974 captures）、54,242,435、1,232 tracked、seed
  2,693,851（历史）。**size 档**（`VELA_SIZE_OPT=oz|os|off`，默认 `oz`）未达
  减半：compiler 8,412,672→4,976,128 B（−40.85%）、seed 2,719,827→1,767,303 B
  （−35.03%）、vela-pkg.exe 345,600 B（脚本减半使 size 档产物由 418,816 降到
  345,600），完整稳态构建约 428s；内容哈希构建/测试缓存（仅 Vela，`f777fa3`）
  热实测（`team/scripts-core` 分支）`build\build.exe -Quiet` 0.78–1.1s、热全量
  测试 1.0s，经未改 PowerShell stage0 `tools\build.ps1 -Quiet` 热全量 3.3s
  （未达 100×/2.5s）；**脚本源码已减半**（`88165cd`/`6590f11`：四项 5,636 行/
  203,676 B → 2,717 行/99,734 B，48.2% 行/49.0% 字节；非代码量减半：纯代码行
  4,744→2,698 −43.1%，注释 572→19、空行 320→0、2 空格缩进）。
  **“运行时仍依赖自研 C”已不成立**；仍有 FFI/OS 边界、PowerShell stage0、
  MSVC/UCRT 库目录、预编译 seed、Windows-only ABI 等残余（见 SELFHOST_CLOSURE）。
- **std 模块（18 个）**：bytes、collections、encoding、fmt、fs、io、iter、math、
  mem、net、path、str、sync、sys、test、text、thread、time。
- **FFI/std 边界（task-37，合并 `765ebc9`；safety-api，`7ea5821`）**：47 个
  `unsafe extern c def` 全部集中在 `sys/windows.vel`；业务模块 0 extern；
  `std.sys` 是 typed PAL 门面，但仍是 std 模块、Windows-only、不是独立
  `vela.pkg` 包。safety-api 第一切片：`std.mem` 的
  `block/release/load_i64/store_i64/load_byte/store_byte/copy/fill` 与对应 8 个
  `std.sys.mem_*` 改 `unsafe def`；`std.bytes` 裸访问 `text_at/store_text/
  load_u8/store_u8/append_bytes` 改 `unsafe def`，`Buffer` 加私有 token 变
  move-only；`std.sync.Channel` 改为不透明 typed handle（私有 int raw、无安全
  构造/codec、invalid 安全返回错误）；`channel_to_word/from_word`、mutex/condvar
  codec、`channel_free/mutex_free/condvar_free`、`mutex_unlock`、`condvar_wait`、
  `thread.join`、`net.shutdown` 等改 `unsafe def`；`mutex_lock`/wake/`spawn`/
  `close_socket` 仍安全。unsafe 内部仍无运行期边界/悬垂/double-free/数据竞争
  检查；`Mutex`/`Condvar`/`Channel`/`Thread` 仍无 RAII/Drop/guard、`Mutex<T>`+
  poisoning、Send/Sync、泛型通道、typed thread spawn、M:N → **task-38 未完成**。
- **当前开放缺口/任务**：task-38 `std.sync`/`std.thread`（RAII/Drop/guard、
  `Mutex<T>`+poisoning、静态 Send/Sync、泛型通道、typed thread spawn、M:N）；
  task-39 内存行为（**第一切片已落地 `2581dd1`**：encoding/str/path 线性化；
  8 KiB encoding 峰值 651.2 MB/385ms → 2.68 MB/17ms；新 100 KiB 42ms/8.5MB；旧
  base64 100 KiB 理论 8.89GB；仍有 `memory_text_linear` 回归门禁；仍开放 Vela
  concat malloc 不释放/runtime `ll_concat_into`、arena 回收、std 其他 O(n log n)
  复制、compiler/tools 拼接审计与分配统计/上限/OOM）；task-40 完整语言设计基线
  **已完成（`7a21b21`）**——`docs/LANGUAGE_DESIGN_BASELINE.zh-CN.md`：11 域 241 条
  机制、P0 42/P1 140/P2 59、19 个提案；宏/注解/cfg/const eval/`import *`/
  re-export/分组导入/`pub(crate)`/模块接口/prelude/完整 trait/切片等仍是结构性
  空白（未实现）；task-25 完整内存/安全引用模型（**in_progress，第一、第二切片
  已合入 `c79dbc7`/`de21926` 但远未完整**）：已有 `&T`/`&mut T`、`&place`/
  `&mut place`、`*r` 读/写、函数参数引用、保守词法借用检查、`&T` Copy/`&mut T`
  move-only、解释器 `interp_ref.vel` + LLVM 双路径、返回引用+单输入生命周期
  省略、`&*r`/`&mut *r` 重借用、`*r += v`、通过引用调方法，11 run + 42 refuse；
  typed raw pointers 已全 pointee（ptr-model）但无 provenance，越界/悬垂/双重
  释放仍 UB 未检测；仍缺 NLL/显式生命周期参数（`'a`）、多输入引用消歧、引用
  字段/struct/enum/数组/闭包/全局聚合、方法返回引用、引用与 raw pointer/FFI 转换、
  Send/Sync/async 引用、`Drop`/部分移动、provenance/边界/UB 检测、数组/`str`/
  `bytes` 切片视图（只有 `str` 的 `s[a:b]`/`s[a:]`）；借用是根绑定粒度
  （`&mut s.a` 与 `&s.b` 冲突）。安全引用仍保守，**不可宣称比 Rust 安全**；
  task-25 完成前不得声称内存安全或生产成熟。本文件“当前真实清单”中仍写
  “C runtime / extern c 直接声明”的行已按当时事实修正；safety-api 与 safe-refs
  的更正见下方专节；更全面的缺口见 FEATURE_GAP_MATRIX 与 ROADMAP。

### safety-api 第一切片：安全边界收紧（team/safety-api，基于 main `cb7bb13`，2026-12-30）

本切片只做“安全代码不能触达未检查 UB”的诚实收紧，**不是** task-38/task-25
的完成；未改 `compiler/**`、`tools/**`、seed：

- **`std.mem`**：`block`/`release`/`load_i64`/`store_i64`/`load_byte`/`store_byte`/
  `copy`/`fill` 改为 `pub unsafe def`（0 extern；函数体只调 `std.sys`）。typed
  `alloc_int/alloc_u8/alloc_i32/alloc_float`、`null_*` 保持安全（产出指针值不是
  UB；load/store/offset/ptr_to_int/ptr_free 仍只在 unsafe 中可用）。`std.sys`
  对应的 8 个 `mem_*` 也改为 `unsafe def`，安全代码不能绕过 `std.mem` 调用
  `sys.mem_load_i64(1, 0)` 之类裸地址入口。
- **`std.bytes`**：借用区域入口 `text_at`/`store_text`/`load_u8`/`store_u8` 与
  `append_bytes` 改为 `unsafe def`；`append_bytes` 从 `Buffer` 方法改为顶层
  `bytes.append_bytes(b, address, count)`（本编译器方法不能是 unsafe def）。`Buffer`
  增加私有 `token` 字段成为 move-only，旧“复制 struct 得到两个别名后 double free”
  的安全代码路径被所有权检查拒绝；`buffer()` 与 `Buffer` 方法仍安全，并在内部
  `unsafe { }` 中访问自己拥有的块。仍无自动 Drop（不 finish/release 就泄漏）。
- **`std.sync`**：channel 句柄由 `int` token 改为不透明 typed `Channel { raw: int }`
  （字段私有，无安全构造/word codec）：`channel_new(capacity) -> Channel`，所有
  `channel_*` 接受 `Channel`；invalid（raw 0，创建失败）的安全操作返回
  `SendInvalid`/`RecvInvalid`/False/-1 且不解引用。旧 `channel_send(1, 10)` 直接
  类型错误，`sync.Channel(1)` 被私有字段构造检查拒绝。`channel_to_word`/
  `channel_from_word`、`mutex_to_word`/`mutex_from_word`、`condvar_to_word`/
  `condvar_from_word`、`channel_free`、`mutex_free`、`condvar_free`、`mutex_unlock`、
  `condvar_wait` 为 `unsafe def` 并写清前置条件；`mutex_new`/`mutex_valid`/
  `mutex_lock`（成功或安全阻塞）/`condvar_new`/`condvar_valid`/`condvar_wake_one`/
  `condvar_wake_all`/`channel_valid` 仍安全。
- **`std.thread` / `std.net`**：`thread.join` 与 `sys.thread_join` 改为 `unsafe def`
  （Thread 是 Copy，join 消费 OS 句柄；重复 join/副本 join 是未检查的句柄消费）；
  `thread.spawn(entry:(int)->None, arg:int)` 仍是安全单字入口，worker 在 `unsafe`
  块中用 codec 还原 typed 句柄。`net.shutdown`/`sys.shutdown`（释放 WSADATA 堆块，
  二次调用即 double free）改为 `unsafe def`；`close_socket` 保持安全（重复 close
  由 Winsock 报错）。
- **既有实现要点**：本仓库 `defer` 是函数级（parser 把它挂到每个 `return` 上），
  `std.sync` 的 channel 解锁因此改为函数开头注册并加 `locked` 守卫，invalid/锁失败
  路径不会执行未生效的 unlock；`sync_typed_channel` 实测 invalid channel 安全。
- **测试**：新增 native `sync_typed_channel`、`ok` `mem_typed_alloc_safe`、28 个
  refuse（8 个 mem 裸地址入口、sys 绕过、bytes 借用入口/Buffer 复制、sync 四个
  codec、channel codec/free/构造/int 实参、mutex/condvar free/unlock/wait、
  net.shutdown、thread.join）；`std_private_ctor` 的 Buffer 构造参数数随新增 token
  字段更新（诊断 golden 不变）；既有示例/测试输出 golden 未变。

### task-39 第一切片：stdlib 线性构建（team/std-memory，2026-12-29）

**已修**（均在 `library/std/src/**`；公开函数签名、返回类型、错误文本与边界行为不变，
旧 golden 不变）：

- `std.encoding`：`hex_encode`/`hex_decode`、`base64_encode`/`base64_decode`、
  `base64url_encode`/`base64url_decode`、`percent_encode`/`percent_decode`、
  `utf16_encode`/`utf16_decode`（LE/BE 包装同）、`utf32_encode`/`utf32_decode`。
  旧实现用 `out = f"{out}..."` 每段分配一份含整段前缀的新串，runtime concat 又从不
  释放旧串，输入 n 字节复制/分配 O(n²)。现在每个函数用 runtime byte-buffer 句柄
  （`rt_new`/`rt_int`/`rt_text`，16 B 起倍增/realloc，末尾一次物化并 release），
  容量按最坏输出大小预留；错误返回前 `out_discard` 释放。`base64url_encode` 直接
  用 URL 字母表一次编码并省略 padding（不再 encode + 两次 `str.replace` + 裁尾）；
  `base64url_decode` 用缓冲还原 padding。`base64_decode` 逐字节读取，不再每组 4 次
  `substr`。`utf8_validate` 将严格规则内联进单字节循环（与 `scan_scalar` 相同判定与
  错误文本；`Utf8Decoder`/`utf8_codepoint_count` 仍走 `scan_scalar`）。
- `std.str`：`replace`、`upper`、`lower`、`repeat`、`pad_left` 改为同一 runtime
  byte-buffer 线性构建；`replace` 内联前向搜索（不再每次匹配调用用户函数）；
  `to_str_f` 的零填充改走 `pad_left`。`pad_left` 的空 fill 旧实现永不终止，现返回
  原串（唯一有意的行为修正；非 golden 路径）。
- `std.path.normalize`：段累积与 `..` 回退改为可截断的 runtime byte-buffer（尾字节
  扫描/截断不复制），消除每段 `f"{out}\\{seg}"` 与 `last_index_of(out)` 的 O(n²)。

**为什么不用 `std.bytes.Buffer`／`std.text.TextBuilder`：** `bytes.Buffer` 基于
`mem.block`，仅编译路径可用；encoding 的现有 `run` 用例要求编译+解释双跑，且
`std.text` 导入 `std.encoding`（其 `String`/`TextBuilder` 已用同一 runtime 句柄），
encoding 反向导入 `std.text` 会构成 import cycle。因此 encoding/str/path 各自定义
私有 `out_new`/`out_finish`/`out_discard`/`out_fail` 包 `rt_*`。热循环直接调用
`rt_int` 等内建而不经用户函数包装：解释器当前在循环中反复调用用户定义函数会累积
消耗其固定 200000 个栈 cell（实测 95,000 次最小 wrapper 调用通过、100,000 次耗尽；
直接内建调用 100,000 次通过），大输入在解释器下不能每字节调用一次 helper。
公开签名无分配失败通道（旧实现同样没有），失败统一经
`out_fail()` → `panic("<module>: allocation failed")`，绝不返回截断结果。

**可复现测量**（`tests/bench/memory_encoding.vel`，native，`now()` 计时；旧/新各编
译为独立 exe；峰值为 1–2 ms 轮询 `PeakWorkingSet64` 的 3 次中位数，含进程基线）：

| 场景 | 旧实现 | 新实现 |
|---|---|---|
| encoding 8 KiB（base64/hex/percent/base64url 编+解） | 峰值 651.2 MB；直跑墙钟中位 385 ms | 峰值 2.68 MB；17 ms |
| encoding 4 KiB | 峰值 162.87 MB | — |
| encoding 64 KiB / 100 KiB / 1 MiB | 旧实现未跑（危险；理论见下） | 35 / 42 / 308 ms；峰值 6.4 / 8.5 / 60.9 MB |
| utf 8 KiB（UTF-16LE/UTF-32LE 编+解） | 72.11 MB；60 ms | 2.63 MB；15 ms（64 KiB 24 ms） |
| str 8 KiB（upper/lower/replace/pad_left/repeat） | 107.13 MB；79 ms | 2.79 MB；15 ms（64 KiB 21 ms） |

旧 `base64_encode` 理论分配：G=ceil(n/3) 组、每组 4 次拼接，L=4G 个字符逐字符追加的
累计分配 = L(L+1)/2 字节；n=8192 → 59,672,350 B；n=100000 → 8,889,311,116 B
（≈8.28 GiB，与事故 ~9 GB 一致）。旧 `hex_encode` 为 n(2n+1) B（100 KB →
20,000,100,000 B）。新实现为倍增缓冲 + 一次物化，O(n) 分配/复制。

**回归与等价性：**

- 新增 `run` 用例 `memory_text_linear`（`tests/cases/core/memory_text_linear.vel`，
  golden `tests/golden/memory_text_linear.out` 1954 B，已加入 `tests/manifest.txt`）：
  64 KB 确定性二进制经 base64/hex/percent/base64url 编解码 round-trip；20 KB 多字节
  UTF-8 经 UTF-16LE/BE、UTF-32LE/BE 编解码；64 KB ASCII 经 upper/lower/replace/
  pad_left/repeat；16 KB 深路径 `normalize` 与 8000 级 `a/../` 抵消；以及错误/空输入
  边界。只打印长度、校验和、首尾字节，不打印大输入。编译运行约 40–90 ms，解释约
  3.3 s（在线性实现内，主要受解释器开销影响），两者输出逐字节一致。
- 旧/新 benchmark exe 在 2048/4096/8192 三档 × encoding/utf/str 三模式下，去掉时间
  字段后的长度/校验和/round-trip 输出逐一相同。`path.normalize` 旧算法 vs 新实现
  183,708 条确定性用例 0 差异；`str.replace/upper/lower/repeat/pad_left` 1,770 条
  deterministic 用例 0 差异。
- 过滤测试（`build\build.exe -TestOnly -Fast -Filter ...`）：`memory_text_linear`、
  `encoding`（8）、`text`（4，含 `owned_text`）、`path_normalize`、`str`（67）、
  `io`（33）、`net`（5）全部通过。
- 提交前全量（`build\build.exe -TestOnly -Quiet`，一次性）：**463 passed, 0 failed
  （463 checks, 873 captures）**；`tools\check-repository.ps1`：`RESULT: ok`
  （1,060 tracked files，limit 5 MB，无生成/非语言产物）。

**解释器 `owned_text` 事件（未改编译器，如实记录）：** 接入后 `owned_text` 在解释器
下报 `index -4 out of range for array of length 4429824 @ compiler/pkgs/driver/src/main.vel:20866`。
二分确认是既有解释器长循环/栈生命周期脆弱性（`OWNED_TEXT_COLLECTIONS_FILEIO` §6.3
记录的同类问题）：`owned_text` 的 5000 次 `push_ascii_byte` 结果循环在基线通过，
但 stdlib 代码/字面量增长后跨过其非单调阈值（缩减到 1 次 push 仍触发）。把每个
模块重复的 `panic("...: allocation failed")` 字面量与分支收敛为单点 `out_fail()`
后恢复通过；根因仍在解释器（`compiler/**` 属其他 agent/范围，本切片未改），仅记录
为已知风险。

**未修/仍开放（不能宣称内存安全）：**

- runtime `ll_concat_into`（f-string/`concat` 降级）仍是 `f_malloc` 且从不 free：
  任何一次字符串拼接仍泄漏一次堆分配。本次热点不再走该路径，但字符串内存模型、
  arena/回收、统计/上限/OOM 策略仍未解决（G-29/G-30/J-06/J-20，task-39 后续与
  task-25）。
- `str.join`、`io.read_all`、`bytes.text_at`、`sys.bytes_text` 仍是二进制计数器/
  二分平衡的 O(n log n) 复制（非 O(n²)，未改）。
- `str.int_text`/`str.hex_of` 仍逐位前置拼接（输出 ≤20 字符，有界，未改）；
  `io.FileWriter.pending` 仍 `f"{pending}{text}"`，但缓冲在 ≥8192 B 时 flush，单次
  增长有界（未改）。
- `std.text.utf8_codepoint_count`/`Utf8Decoder.next` 仍每标量调用 `scan_scalar`
  （大输入在解释器下仍受上述长循环脆弱性影响；未改）。
- 编译器/工具内部（`compiler/**`、`tools/**`）的拼接热点未审计/未改（超出本切片
  提交范围；G-30 仍开放）。`std.bytes.Buffer` 仍仅编译路径；`String`/`Buffer` 仍无
  自动 Drop；编码/str/path 的分配失败为 panic（公开签名无错误通道，旧实现同样无法
  报告）。

## 当前真实清单

`library/std/src/` 现有模块（按域归类）：

| 域 | 当前有什么 | 明确缺口 / 为什么还不成熟 |
|---|---|---|
| 字符串/文本 | `str` 字节层：`slice` 受检字节切片、惰性 `Split`/`Lines` 迭代器、`Parts` trait 与无固定片段数的泛型平衡 `join`；`text` 严格 UTF-8 层（`char_count`/`chars`/`char_at`/`slice_bytes`/`slice_chars`/`lines`/`split`/`join`，`TextError` 含 `InvalidUtf8`/`OutOfRange`/`NotBoundary`/`Range`/`EmptySeparator`/`AllocationFailed`）；**task-21 新增** move-only `String`（验证不变量，`push_str`/`push_scalar`/`push_ascii_byte`/`truncate_bytes`/`clone`/`finish`/`release`，`len` 为 Unicode 标量数、`byte_len` 为字节数）与 `TextBuilder`（原始 byte sink，`append_byte`/`append_str` 组装、`finish` 整体 UTF-8 校验并释放）；详 [TEXT_FMT_IO.zh-CN.md](TEXT_FMT_IO.zh-CN.md) 与 [OWNED_TEXT_COLLECTIONS_FILEIO.zh-CN.md](OWNED_TEXT_COLLECTIONS_FILEIO.zh-CN.md) | 仍没有 Unicode 字素、规范化、大小写折叠、显示列宽；`join` 以 48 层二进制计数器平衡（超过 2^48 段正确但退化），没有 rope；`f"..."` 仍未接入 `Display`；owned 资源无自动 Drop（须显式 `finish`/`release`，遗漏即泄漏到进程结束）；`bytes.Buffer` 仍仅编译路径 |
| 格式化 | `fmt`：`Display` trait（int/str/bool 实现，用户类型可 `impl Display`）、泛型 `show`/`format`、`FormatSpec`（标量宽度、fill、left/right/center 整数对齐代码 + 校验）、`format_fixed`、`FormatError` | 宽度按 Unicode 标量而非显示列/字素；无 float 默认 `Display`（`to_str_f` 截断且需显式 precision）；无 printf 模式串解析/本地化；f-string 插值不经过 `Display` |
| 字节/编码 | `bytes`（借用 `mem` 区域与文本互转：`text_at`/`store_text`/`count`/`load_u8`/`store_u8`；`text_at` 改为平衡二分拼接，O(n log n) 字节复制；新增拥有型可增长 `Buffer`：`mem.block` 分配、最小 8 字节翻倍扩容、1 GiB 策略上限、`push`/`append_text`/`append_bytes`/`reserve`/`byte_at`/`set_byte`/`clear`/`truncate`/`text`/`finish`/`release`，越界和非法字节返回 False，`append_bytes` 拒绝与自身存储重叠，`finish`/`release` 释放存储）。`encoding`（hex、标准 Base64；UTF-8 严格校验/码点计数/单 Unicode scalar 编码；新增 `Utf8Decoder`/`ScalarResult` 标量游标与 `utf8_decoder`，和 `utf8_validate`/`utf8_codepoint_count` 共用 `scan_scalar`，拒绝过长编码/代理/超范围/截断/坏续字节并带字节位置，出错不前进；新增 `BomKind`/`bom_kind` 与 `UnicodeResult`/`decode_unicode`：按 UTF-8、UTF-16LE/BE、UTF-32LE/BE 的 BOM 去标记后严格解码（先判 4 字节 BOM 再判 2 字节），无 BOM 按 UTF-8，错误位置相对去 BOM 后的载荷；UTF-16LE/BE 显式端序编解码含代理对；UTF-32LE/BE 显式端序；percent-encoding 按 RFC 3986；URL-safe Base64 无 padding；失败返回 `Decoded`/`Invalid` 或 `UnicodeInvalid` 并带原因） | 仍只有字节与基础编码层；借用区域读写与 `Buffer` 只能编译运行（解释器无裸内存原语），且结构体按值复制会复制裸地址，目前是明确的单所有者约定，尚无 move/析构检查；没有跨块流式转码/增量 UTF-16/32 解码器、没有写 BOM 的编码器、没有 Unicode 规范化/大小写折叠/字素；没有 URL/CSV/TOML/YAML 应用编解码 |
| 容器/算法 | 固定 64 槽、int/str 专用的玩具 `list`/`map` 已删除；`Box[T]`/`Pair[A,B]` 值容器；**task-21 新增** `std.collections.List[T: Codec]`（长度前缀记录 + 20 位十进制偏移索引，runtime byte buffer 增长，`list_new`/`push`/`get`/`pop`/`len`/`is_empty`/`clear`/`clone`/`release`）与 `Map[K: Codec, V: Codec]`（可增长关联表，`map_new`/`put` 新建或更新/`get`/`contains_key`/`len`/`is_empty`/`clear`/`release`）；`Codec` trait（`encode`/`decode`/`same`，内建 `int`/`bool`/`str`，用户可 impl）；测试 `collections_grow` 300 int / 变长 str / bool / 用户 `Id` / 100+ 键 Map 增长与释放，编译与解释逐字节一致 | `Map` 是线性扫描 O(n) 关联表，无哈希、无 remove/tombstone，更新旧 value 字节留作垃圾直到 release；`List` 无 for-in 迭代器；元素类型必须可直接按值传递且支持 `Codec`（非 Copy 元素未支持）；无 Set/Deque/Heap；`Codec` 记录编码由库和用户共同约定（无泛型 derives） |
| 错误处理 | 内建泛型 `Option[T]`/`Result[T,E]` 与 `?` 早返回已落地；各域 API 自带带载荷错误枚举（如 `DecodeResult`、`TextError`、`FormatError`、`IoError`（含 `NotFound`/`PermissionDenied`/`IoReadFailed`/`IoWriteFailed`）、`Ipv4ParseResult`）配合穷尽 `match`；固定 `Ok(int)`/`Err(str)` 的玩具 `result` 模块已删除 | 没有统一错误 trait/来源链/`From` 转换；旧整文件 `io` 仍保留 bool/空串兼容 API；`?` 不能用于带 `defer`/`errdefer` 的函数；没有错误上下文附加/回溯；generic struct 方法的返回类型在赋值上下文中有检查缺口（task-21 测试曾把 `List.clear()->bool` 赋值给 `Result` 局部而被 checker 放行，LLVM 随后拒绝；见 OWNED_TEXT_COLLECTIONS_FILEIO 文档） |
| 数学/数值 | `math`、int/float 基本运算、部分 `sqrt/pow` 等 | 没有随机数（更无 CSPRNG）、统计、矩阵、复数、大整数、常量集合；浮点转换和格式化语义不统一 |
| 时间 | `time` 的秒/毫秒、hms/mss；UTC 时间戳与 proleptic Gregorian 日历互转（days_from_civil/civil_from_days、weekday_from_days、闰年/月长）；严格 format_utc/parse_utc（YYYY-MM-DDTHH:MM:SSZ，0000–9999）返回域专用 UtcResult；内部补零/解析辅助 `two_digits`/`four_digits`/`parse_digits` 已私有 | 仅 UTC 与公历，无本地时区/DST、时区数据库、Instant/Duration 分离、单调时钟保证、亚秒/闰秒、宽松解析、本地化格式；`now_seconds` 仍过 float，精度/范围未成熟 |
| 路径 | 纯 Vela 的 `path`：basename/dirname/extension/stem/combine/is_absolute/is_relative/normalize/separator，均为词法操作；内部 `is_separator`/`without_trailing` 已私有；`normalize` 接受 `/` 与 `\\`、折叠空段/`.`，相对路径保留无法抵消的 `..`，drive、Unix root 与 UNC `\\\\server\\share` 根不越界 | 仍无 glob、大小写/长路径规则、链接解析；`combine` 暂不能叫 `join`，因为模块限定调用与 `str.join` 冲突时当前解析器不能区分 |
| 文件系统 | `io` 旧整文件读写（保留缺失=空限制）；`fs` 删除/重命名/通过 shell + 临时文件列举；**task-21 新增** 类型化真实文件句柄：`open_reader`/`create_writer`/`append_writer`、`read_entire_file`/`try_read_file`/`write_entire_file`、缓冲 8 KiB 的 `FileReader`/`FileWriter`，缺失→`Err(NotFound)`、空文件→`Ok("")`，权限错误→`PermissionDenied`，目录 open 失败；`FileWriter` 自动/显式 flush 错误可检测 | 仍无元数据/大小/权限查询、目录遍历、seek、删除 via handle、原子替换、符号链接；列举仍依赖 shell+scratch；buf 成功不等于落盘，需要 flush/close 的 Result；无文件锁/异步 IO；编码路径对非 ASCII 路径仍依赖 Windows ANSI 代码页 Win32 API（经 `std.sys`；无 C runtime） |
| 进程/环境 | `io` 的 getenv/env_or/shell、内置 arg | 没有 argv 结构化封装、stdin/stdout/stderr 分离、捕获与管道、退出码/信号语义、超时、子进程生命周期 |
| I/O 与序列化 | `io`：旧整文件 bool/空串 API（兼容保留）；`try_write_file`、`lines`/`count_lines`、`write_joined`；类型化 `Reader`/`Writer` trait、零拷贝 `StrReader`、`StdoutWriter`/`StderrWriter`/`CountingWriter`、泛型 `read_all`/`copy`/`write_all_to`（`ReadOutcome`/`Result[int, IoError]`，short write 检测，`?` 传播）；**task-21** 缓冲 `FileReader`/`FileWriter` 实现同一 Reader/Writer，`try_read_file` 真正区分缺失/空；已删固定槽 `read_lines`/`write_lines`；固定 64 槽旧 JSON 玩具模块保持删除 | 无可增长内存 Writer 接 `String`（`FileWriter` 可用但内存 Writer 未接）、无缓冲带位置/随机访问文件流；无 async IO；无 JSON/CSV/TOML/YAML 序列化模块；旧 `read_file`/`lines(path)` 仍缺失=空（文档注明）；`IoError` 无 OS 错误码/路径上下文变体（只有 reason/path 文本） |
| 网络 | 新增纯 Vela `library/std/src/net/mod.vel`：IPv4 的阻塞 TCP 与 UDP（`startup`/`shutdown`；TCP listen/connect/accept/send_text/recv_text；UDP udp_bind/udp_send_to/udp_recv_from 带来源 IPv4/端口、支持零长度数据报；`resolve_ipv4` 经 OS getaddrinfo 取第一个 IPv4 结果，`tcp_connect_host` 解析后连接；临时端口读取、close；`set_recv_timeout`/`set_send_timeout` 设 socket SO_RCVTIMEO/SO_SNDTIMEO；`Ipv4ParseResult` 的 `parse_ipv4` 严格解析 dotted-quad 为 32-bit 值（拒绝非数字、空段、越界、前导零、段数错误并带字节位置），`format_ipv4` 反向格式化；多个 Result 枚举携带 Winsock 错误码） | 仍只有 Windows `ws2_32` ABI 上的 IPv4 TCP/UDP 起步；没有地址列表/多个结果、IPv6、非阻塞/连接超时/取消、地址抽象、TLS、HTTP；`resolve_ipv4` 只保留 OS 解析的首个 IPv4，不是完整 DNS 客户端。socket 收发超时已测 recv 定时返回 WSAETIMEDOUT，不代表连接超时或取消能力。没有 C runtime wrapper 或 `vela_llvm_*` 导出，网络逻辑在 Vela 源码里；**task-37 后 `net` 业务模块 0 extern、无 unsafe**，OS socket ABI 集中在 `std.sys`/`sys/windows.vel`（`std.sys` 是安全 typed 门面，仍是 std 模块、Windows-only）；仍不把它叫作成熟网络库 |
| 并发/同步 | `std.thread` 提供真实 OS 线程、等待/释放句柄的 `join`（入口 `(int) -> None`、无返回值）和 CPU 数；`std.sync` 提供真实互斥锁、可在互斥量上等待的条件变量，以及纯 Vela 有界多生产者/多消费者 word 通道（`channel_new/send/recv/try_send/try_recv/close`、可区分关闭/空/满的枚举结果，close 后先排空再 `RecvClosed`）。条件变量要求谓词循环，通道队列和等待策略在 Vela 中，OS 原语经 `std.sys`/生成的 `vl$os_*` helper。`examples/thread.vel` 用 3 个 OS 线程共享一个有界通道完成 6 个任务并汇总结果。`std.async` 试验库已删除；`async`/`await` 核心（`Future`/`Promise`、`then`/`map`/`flat_map`/`recover`、`block_on`）与协作 `cancel`/`TaskGroup` 已内建并有 compiled+interpreted parity 测试。 | 没有泛型/强类型通道（消息只是一个 64 位词）、`Send`/`Sync` 静态隔离、所有权/生命周期或线性句柄；无超时等待、select、读写锁、原子、poisoning；锁/条件变量/通道 API 是 Windows-only 阻塞原语且要求调用者遵守释放契约。当前 typed handle 仍不足：`Mutex`/`Condvar` 是 Copy typed handle 且公开 `to_word`/`from_word`（不安全的手工跨线程契约），channel 仍是 `int` 堆 token，`std.thread` 仅 `(int) -> None` 单字入口、typed handle 无法跨线程 → **task-38** 重做（RAII/Send-Sync/泛型通道/typed thread spawn）；async 执行器是单线程 FIFO、无 M:N 并行，无 async 方法/async lambda；不再用标准库模块冒充 async 运行时 |
| 随机/哈希/加密 | 无 | 无 PRNG/密码学随机、哈希、HMAC、摘要、密码学原语；不是“以后加几个函数”，需要成熟安全边界 |
| 压缩/归档 | 无 | 无 zlib/deflate、gzip、zip/tar 等 |
| 测试/日志/诊断 | `test` 的少量断言、`print`/`panic` | 无结构化断言失败信息、参数化/过滤/benchmark harness、日志级别/结构/目的地、可观测性 |
| 平台/FFI | `std.sys`（安全 typed PAL 门面）+ `std.sys.windows`（47 个 `unsafe extern c def` 的唯一原始 ABI 文件）；`std.mem`（raw-address 底层 + typed 分配包装）；编译器 `llvm_shim` 包（LLVM-C） | FFI 仅支持标量参数、typed raw pointer（`*const T`/`*mut T`）和 `str` 输入，不能返回 `str`/结构；`mem` 的公开包装是 raw-address 底层（`std.mem` 仍暴露裸 `int` 地址），typed raw pointers 仅标量 pointee、无 provenance，越界/悬垂/双重释放仍 UB 未检测；平台差异没有类型抽象（Windows-only）；能力边界仍是词法 `unsafe` + 人工契约，无 capability/句柄生命周期/模块级策略；完整内存/指针模型与切片视图 → **task-25**（暂停未完成） |

### safety-api 第一切片对“当前真实清单”的更正（team/safety-api，main `cb7bb13`）

下表保留 task-21/task-37 时期的历史描述；其中以下句子已被 safety-api 第一切片
取代（完整合同见 [FFI_SYS_BOUNDARY.zh-CN.md](FFI_SYS_BOUNDARY.zh-CN.md) §4.5/§4.6
与 [CONCURRENCY_MODEL.zh-CN.md](CONCURRENCY_MODEL.zh-CN.md)）：

- “字节/编码”行中 `Buffer` “结构按值复制会复制裸地址…尚无 move/析构检查”：Buffer
  已加私有 `token` 字段成为 move-only（复制别名被拒绝），但仍无自动 Drop；
  `text_at`/`store_text`/`load_u8`/`store_u8`/`append_bytes` 现为 `unsafe def`，
  `append_bytes` 是顶层 `bytes.append_bytes(b, address, count)`。
- “并发/同步”行中 “channel 仍是 `int` 堆 token”“`Mutex`/`Condvar` 公开
  `to_word`/`from_word`（不安全的手工跨线程契约）”：channel 现为不透明 typed
  `Channel`，`channel_to_word`/`channel_from_word` 与锁/条件变量 codec 均为
  `unsafe def`；`mutex_lock`、`condvar_wake_one/all` 仍安全；channel 创建/收发/关闭
  为安全 API（invalid channel 有安全返回值）；free/unlock/wait/join 为 `unsafe def`。
- “平台/FFI”行中 “`std.mem` 的公开包装是 raw-address 底层（`std.mem` 仍暴露裸
  `int` 地址）”：裸地址入口现全部为 `unsafe def`，安全代码不能调用；typed
  `alloc_*`/`null_*` 仍安全。unsafe 内部仍无边界/provenance/double-free 检测，
  这些缺口不变。
- “并发/同步”与“平台/FFI”行中“`std.thread` 仅单字入口、typed handle 无法跨线程”
  仍成立（`spawn(entry: (int) -> None, arg: int)` 安全单字入口、`join` 为
  `unsafe def`；`Mutex`/`Condvar`/`Channel`/`Thread` 仍 Copy、无 RAII/Drop）；但
  `Channel` 已改不透明 typed handle、任务 38 仍开放。**safe-refs 第一、第二切片
  （`c79dbc7`/`de21926`）之后**：内存模型已有 `&T`/`&mut T`、`&place`/`&mut
  place`、`*r` 读/写、函数参数引用、保守词法借用检查、`&T` Copy/`&mut T`
  move-only、解释器 `interp_ref.vel` + LLVM 双路径、返回引用+单输入生命周期
  省略、`&*r`/`&mut *r` 重借用、`*r += v`、通过引用调方法，11 run + 42 refuse；
  但 task-25 仍 **in_progress/未完成**：NLL/显式生命周期参数（`'a`）、多输入引用
  消歧、引用字段/struct/enum/数组/闭包/全局聚合、方法返回引用、引用与 raw
  pointer/FFI 转换、Send/Sync/async 引用、`Drop`/部分移动、provenance/边界/UB
  检测、数组/`str`/`bytes` 切片视图（只有 `str` 的 `s[a:b]`/`s[a:]`）仍缺；
  typed raw pointers 已全 pointee（ptr-model）但无 provenance。安全引用仍保守，
  不是内存安全认证，不得声称比 Rust 安全。

## 本轮落地（字节/文本层增量与可见性收紧）

- `std.bytes.Buffer`：仅原生编译路径可用的拥有型可增长字节缓冲。`buffer(capacity)`
  按请求预分配（0/负值/超过 1 GiB 时不分配，首次写入从 8 字节起），之后从
  max(8, 当前容量) 起按 2 倍增长直到容纳请求；`reserve` 在 1 GiB 策略
  上限之外拒绝请求，扩容先分配并复制成功后才释放旧块，失败不破坏原缓冲。
  `push`（0..255）、`append_text`、`append_bytes`（借用区域，拒绝与自身存储重叠）、
  `byte_at`/`set_byte`、`clear`/`truncate`、`text`（非消费复制）、`finish`（物化并释放）、
  `release` 都有边界/失败返回。`text_at` 改为二分平衡拼接，使 `finish`/`text` 的
  字符串物化为 O(n log n) 字节复制，而不是旧实现的 O(n²)。
- 所有权边界是明确的，不是隐藏的：`Buffer` 拥有裸块；`finish`/`release` 释放它并
  重置字段，`release` 第二次返回 False；因为语言尚无 move/析构，结构体按值复制仍
  会复制裸地址，复制出的两个 Buffer 别名同一块内存，只能由一个所有者释放。这个
  约束写在模块注释和本条里，解释器无法运行 Buffer（`mem` 原语仅编译路径有）。
- `std.encoding`：新增 `Utf8Decoder`（私有字段 + `next`/`position`/`reset`）、
  `ScalarResult`（`Scalar(value, start, next)`/`ScalarEnd`/`ScalarInvalid`）和
  `utf8_decoder`。严格规则与错误文本由 `scan_scalar` 单点实现，`utf8_validate`
  与 `utf8_codepoint_count` 也改走它，因此校验器、计数器和游标不会各说各话；出错
  返回第一个坏字节位置且游标不前进，调用者重试得到同一错误而不是跳过。
- `std.encoding` 的 BOM 层：`bom_kind` 返回 `BomKind`（`NoBom`/`BomUtf8`/
  `BomUtf16Le`/`BomUtf16Be`/`BomUtf32Le`/`BomUtf32Be`），四字节 BOM 先于二字节
  BOM 判断，避免 UTF-32LE 被误认成 UTF-16LE；`decode_unicode` 返回 `UnicodeResult`
  （`UnicodeUtf8`/`UnicodeUtf16Le`/`UnicodeUtf16Be`/`UnicodeUtf32Le`/`UnicodeUtf32Be`/
  `UnicodeInvalid`），去掉 BOM 后按对应编码严格解码并返回文本与识别出的编码，
  无 BOM 按 UTF-8，错误偏移相对于 BOM 之后的载荷；不会输出替换字符或静默截断。
- 可见性收紧（遵循文件=模块、默认私有）：`encoding` 内部辅助 `hex_digit`/`hex_value`/
  `b64_value`/`utf8_cont`/`utf8_width`/`utf8_decode_at`/`utf16_read_unit`/`utf16_unit`/
  `utf16_scalar_utf8`/`utf32_read_unit`/`utf32_unit`/`percent_hex`/`percent_unreserved`
  改为私有；`str.is_space`/`str.is_digit`、`path.is_separator`/`path.without_trailing`、
  `time.two_digits`/`time.four_digits`/`time.parse_digits`、`net.make_socket`/
  `net.prepare_addr`/`net.make_udp_socket`/`net.ipv4_text`/`net.set_timeout_option`
  改为私有。示例 `examples/time.vel` 改用公开的 `time.format_utc`/`time.hms`/`time.mss`，
  不再依赖补零辅助。
- 新增回归：`tests/cases/core/bytes_buffer.vel`（native，覆盖空缓冲、3→4→8→16→32→64→128→256→512→1024
  的容量增长、NUL/高位字节、借用块 append、别名/越界/非法值拒绝、reserve/truncate/clear/
  finish/release 生命周期）；`encoding_utf8_decoder.vel`（interpreted+compiled，1/2/3/4 字节标量边界、
  NUL、空串、End 重复、reset、错误不前进以及 15 类畸形输入的字节偏移与校验器一致性）；
  `encoding_unicode.vel`（interpreted+compiled，全部 BOM 种类/优先级与五种编码的
  有效/空/奇数长度/截断代理/孤立低代理/坏代理对/超范围/长度非整倍错误）；
  `std_private_fn`/`std_private_field`/`std_private_ctor` 三个拒绝用例固定
  “私有函数不可访问、私有字段不可访问、含私有字段的 struct 不可跨模块构造”。

## task-14 落地（UTF-8 文本、格式化、类型化内存流）

详表、语义与剩余缺口见 [TEXT_FMT_IO.zh-CN.md](TEXT_FMT_IO.zh-CN.md)。摘要：

- `std.str`：`slice(s, start, end) -> Option[str]` 受检字节切片；`split(s, sep)`
  与 `lines(s)` 改为惰性迭代器（`Split`/`Lines`，无 64 段上限）；新增
  `Parts` trait 与泛型 `join[P: Parts]`，以 48 层二进制计数器平衡累加
  （每个字节 O(log k) 次复制，避免逐片段重拷前缀）。删除旧固定槽
  `split(..., out)`/`lines(..., out)`/`join(parts, n, sep)`/`join_lines`。
  `Lines` 去除 CRLF 的 CR、末尾换行不产生多余空行；`io`/`fs`/示例同步迁移。
- `std.text`：严格 UTF-8 层，复用 `encoding.Utf8Decoder` 规则。新增
  `char_count`/`is_valid`/`chars`（`CharSeq`）/`char_at`/`slice_bytes`/
  `slice_chars`/`lines`/`split`/`join`/`TextError`+`error_text`。标量迭代与
  切片在产生任何结果前验证整串；错误区分 `InvalidUtf8(reason)`、
  `OutOfRange(index)`、`NotBoundary(byte)`、`Range(start,end)`、`EmptySeparator`；
  标量视图是借用切片，无复制、无替换字符、无截断猜测。
- `std.fmt`：`Display` trait（`int`/`str`/`bool` 实现；用户类型可
  `impl Display`），泛型 `show[T: Display]`、`format[T: Display]`，
  `FormatSpec(width, align, fill)`（对齐用 `left()/right()/center()` 整数代码，
  运行时校验；宽度按 Unicode 标量），`format_fixed`，类型化 `FormatError`。
  无 float 默认 Display（显式 precision 调 `to_str_f`，截断语义），未接入
  f-string 插值。
- `std.io`：新增 `Reader`/`Writer` trait（`mut self` 接收者）与类型化
  `ReadOutcome`/`IoError`；零拷贝 `StrReader`、`StdoutWriter`、`StderrWriter`、
  `CountingWriter`；泛型 `read_all[R: Reader]`（4096 块、平衡累加）、
  `copy[R: Reader, W: Writer]`（`?` 原样传播 Writer 错误、检测 short write、
  Reader 错误映射 `IoReadFailed`）、`write_all_to[W: Writer]`；`try_write_file`
  对写失败返回 `IoWriteFailed(path)`；`lines(path)`/`count_lines`/
  `write_joined[P: Parts]` 迁移到新迭代器；删除 `read_lines`/`write_lines`。
  `read_file` 等旧整文件 API 的“缺失=空”限制保留并注明，故意不提供假的
  `try_read_file`。
- task-21 已补上：**拥有型可增长 UTF-8 `String`/`TextBuilder`、runtime 句柄缓冲、缓冲文件 IO** 与 Codec 型泛型 `List`/`Map`；仍无自动 Drop、无通用哈希 Map、无内存 Writer/异步 IO/Display f-string 集成；详下节与 [OWNED_TEXT_COLLECTIONS_FILEIO.zh-CN.md](OWNED_TEXT_COLLECTIONS_FILEIO.zh-CN.md)。

- 回归：新增 `text_basic`、`fmt_basic`、`str_stream`、`io_stream`（均 `run`，
  解释器与编译逐字节一致）与 `str_library` 示例（重新入 manifest）；
  `io_module` 迁移并更新 golden；拒绝用例 `fmt_refuse_no_display`、
  `std_private_text` 固定约束/可见性诊断。

## task-21 落地（move-only token、拥有型文本、可增长集合、缓冲文件 IO）

详表、API 语义、资源契约与测试见 [OWNED_TEXT_COLLECTIONS_FILEIO.zh-CN.md](OWNED_TEXT_COLLECTIONS_FILEIO.zh-CN.md)。摘要：

- **语言/runtime 基元**（task-21 历史记录；其中 `runtime/vela_llvm_runtime.c` 的 C 实现已在 P0 完全自举收口中删除，当前对应语义由 LLVM 生成的 `vl$rt_*` helper 承担）：新增 move-only 原始 kind `token`（`token_new()`，无运行时数据，仅作静态所有权守卫；结构体含它即非 Copy）与三个双引擎 builtin `rt_new`/`rt_int`/`rt_text`（runtime 句柄分派）。`runtime/vela_llvm_runtime.c` 新增带 SRW 锁、generation tag、slot reuse 的句柄表；字节缓冲用 `malloc/realloc/free`；文件用 `fopen/fread/fwrite/fflush/fclose` 并把 errno 映射为 missing/permission/other/invalid/oom。所有 raw 操作对 stale/double-released/0/-1 句柄返回失败哨兵，不解引用已释放内存。与 main `ccd86b8` 及后续 `bb4c471`（selfhost typed-pointer 生成 helper、BSS 默认 arena）合并时保留 unsafe/FFI 门禁、raw pointer 类型、LLVM 生成 `vl$ptr_*` helper 与 AST 139264 上限；token kind=24、builtin 67–70 避开 main 的 group/pointer 编号。
- **`std.text` 拥有型文本**：`String`（验证 UTF-8 不变量；`string_new`/`string_with_capacity`/`string_from`、`len` 标量数、`byte_len`、`capacity`、`is_empty`、`to_str`/`to_str_copy`、`push_str`/`push_scalar`/`push_ascii_byte`、`clear`/`reserve`/`truncate_bytes`、`clone`、`finish`、`release`）与 `TextBuilder`（raw 字节 sink；`append_byte`/`append_str`/`append_text`/`append_scalar`、`bytes_copy`、`truncate`/`clear`/`reserve`、`clone`、`finish` 验证全串并释放）。`TextError.AllocationFailed`。私有 runtime handles + token 字段；无公共字段可窃取 handle；clone 显式。
- **`std.collections`**：`Codec` trait + `List[T: Codec]`/`Map[K: Codec, V: Codec]`，runtime 字节缓冲 + 20 位十进制长度/偏移记录，无固定元素上限；`collections_grow` 覆盖 300 元素增长、变长 str（空/多字节/长串）、bool、用户 `Id` Codec、Map 更新、100+ 键增长、clone 独立、clear/pop、释放后失败、200 次句柄 churn。`Map` 明确为 O(n) 线性关联表，无哈希/remove。
- **`std.io` 缓冲文件**：`FileReader`（8 KiB 预取）与 `FileWriter`（pending 缓冲，8 KiB 自动 flush，超大队列直写），实现 `Reader`/`Writer` trait；`open_reader`/`create_writer`/`append_writer`/`read_entire_file`/`try_read_file`/`write_entire_file`；`IoError` 新增 `NotFound`/`PermissionDenied`；缺失 vs 空文件可区分；short write、磁盘/目录/权限错误、关闭后复用、双 close 安全。
- **资源/一致性与验证**：编译与解释逐字节一致的新增 run 用例 `owned_text`（1,159 字节）、`io_file`（1,051 字节）、`collections_grow`（1,079 字节）、`runtime_handle_growth`（64 句柄满表后 clone 触发句柄表 realloc 的回归）；拒绝用例 `own_string_copy`（use-after-move）、`std_private_owned`（私有 raw helper 不可跨模块）、`list_refuse_no_codec`（缺 Codec 约束）。合并 `bb4c471` 后重建：阶段 A fixpoint 46,562,009 字节；最终 build fixpoint 46,785,482 字节 identical（种子已 `-RegenerateSeed` 重生成，2,407,649 字节；详 OWNED_TEXT_COLLECTIONS_FILEIO 文档的最终验证记录）。
- **明确未完成/限制**：无自动 Drop/析构，`finish`/`release`/`close` 是显式方法且为借用接收（不静态消费绑定；之后再用由 runtime 安全拒绝）；解释器中存在观察到的长循环后状态问题（约 2000+ 次“循环内调用返回 Result 的方法”后同函数后续结构体方法调用可报 `only a struct has methods`，阈值非单调；`owned_text` 将 5000 字节增长块置后以保持双引擎一致；根因未定位，是诚实限制）；`Token`/raw builtins 是低层机制，stdlib 包装之外可被直接调用但运行时安全；没有 `Display`→f-string 集成、没有内存 Writer/文件元数据/异步 IO、没有哈希 Map。

## 成熟标准库的判定标准

以后新增库不按“有个文件/能跑 demo”验收，而至少按下面几条：

1. **失败可区分且携带原因**：资源缺失、权限、超时、对端关闭和空结果不能被同一个
   bool/空串吞掉。新的编码解码器已经用显式结果类型，但全局错误类型和 `?` 传播还没
   统一。
2. **容量和类型不是隐藏上限**：不能把 64 槽或 int-only 故意叫作 List/Map；通用容器
   需要泛型（或等价的单态实例机制）和明确的扩容/生命周期。
3. **资源所有权与生命周期明确**：句柄关闭、借用的内存区域、错误路径释放、取消后
   不泄漏。`bytes` 的区域是借用的，调用者负责 `mem.release`；这比隐式 GC 更原始，
   不能伪装成成熟容器。
4. **文本与二进制边界正确**：字节长度不等于 Unicode 标量数；格式化、编码、网络
   读写在文本/字节边界上不能靠猜测。
5. **覆盖常用域且可组合**：容器/迭代器、错误、字符串、编码、路径、IO/流、时间、
   随机、并发、网络、序列化和测试至少各有可用的公开接口，而不是只有一个特殊场景。
6. **实现属于 Vela 自身**：库逻辑和语言运行时语义由 Vela 实现；C 只允许是不可避免
   的 OS/LLVM-C ABI 薄边界，见 [RUNTIME_SELFHOST.zh-CN.md](RUNTIME_SELFHOST.zh-CN.md)。
7. **有差异测试与失败路径测试**：每个模块至少覆盖正常、边界、错误和资源释放，
   且解释器与原生后端行为一致。

## 下一阶段顺序

**历史清单（task-21 时期）仍保留在下方 2–5 项；第 1 项已完成、第 2–5 项大部分
仍开放。** 当前（main `6590f11`，2026-12-30）的优先顺序：

1. **已完成（P0 完全自举收口 + task-37 + safety-api）**：C/C++ 跟踪源 0、
   `runtime/` 删除、C 运行时导出 0；运行时语义由 Vela 源码或 LLVM 生成 `vl$*`
   helper 承担；std 的 47 个 OS/C extern 集中在 `std.sys.windows`（业务模块
   0 extern），`std.sys` 是 typed 门面但仍是 std 模块、Windows-only；safety-api
   后裸地址/可伪造句柄/误用 free 入口为 `unsafe def` 或私有字段拒绝（`std.mem`
   裸地址、`std.bytes` 裸访问、`std.sync` codec/free/unlock/wait、
   `thread.join`、`net.shutdown`），`Buffer` move-only、`Channel` typed handle；
   unsafe 内部仍无运行期检查。
2. **下一步（按序）**：task-36 剩余（大模块/SCC、共享状态、可见性、`llvm_shim`
   内部 int 桥、std/tools 包化与根 workspace；llvm-abi 已落 typed `llvm_sys`
   第一切片，当前 129 个 LLVM-C extern）→ task-25 完整内存/安全引用模型（第一、
   第二切片 `c79dbc7`/`de21926` 已合入但远未完整：NLL/显式生命周期参数（`'a`）、
   多输入引用消歧、引用字段/聚合/闭包/全局、方法返回引用、引用与 raw pointer/FFI
   转换、Send/Sync/async 引用、`Drop`/部分移动、provenance/边界/UB 检测、数组/
   `str`/`bytes` 切片视图）→ task-38 `std.sync`/`std.thread` 重做（RAII/Drop/
   guard、`Mutex<T>`+ poisoning、静态 Send/Sync、泛型通道、typed thread spawn、
   M:N）→ task-39 剩余（runtime `ll_concat_into` malloc 不释放/arena 回收、std
   其他 O(n log n) 复制、分配统计/上限/OOM、compiler 内部拼接热点；第一切片
   已落）→ task-19 构建/测试提速（`-Dev` size 档实测 163s → 88s、`VELA_NO_OPT`
   仅 dev、`-Shards N` 6 shards 全量 570/0 冷约 136–181s；内容哈希构建/测试缓存
   `f777fa3` 已合入——热实测（`team/scripts-core` 分支）`build\build.exe -Quiet`
   0.78–1.1s、热全量测试 1.0s，经未改 PowerShell stage0
   `tools\build.ps1 -Quiet` 热全量 3.3s，未达 100×/2.5s（此前 92714b4 的
   0.56s/0.76s/1.10s 与 2.79–4.13s 约 80–95× 为历史）；size 档 `01d8e3f` 已
   合入但二进制未达减半：compiler 4,976,128 B −40.85%、seed 1,767,303 B
   −35.03%、vela-pkg.exe 345,600 B，稳态完整构建约 428s；**脚本源码已减半**
   （`88165cd`/`6590f11`，四项 5,636 行/203,676 B → 2,717 行/99,734 B，48.2%
   行/49.0% 字节；非代码量减半：纯代码行 4,744→2,698 −43.1%，注释 572→19、
   空行 320→0、2 空格缩进）；小工具减半受静态 CRT 地板限制；增量模块/前端
   缓存、并行 lowering/构建未做；100× rustc 未测未达）→ task-15 backlog。
   task-40 语言设计基线已完成（`7a21b21`）。
3. **标准库后续**：通用哈希 Map/Set/Deque/Heap、JSON/HTTP/TLS/时区/日志/测试
   框架/随机/压缩、文件元数据/异步 IO、统一错误模型；见 FEATURE_GAP_MATRIX。

**原 task-21 时期清单（保留为历史）：**

1. **先拆 C 运行时**（已完成：P0 完全自举收口）：不先解决 runtime 归属，就把网络、
   文件系统或容器继续写进 C 只是在扩大假自举。
2. **语言支撑**：泛型/关联类型或单态机制、trait/格式化协议、统一的
   `Result<T,E>`/`?`、模块限定名消歧（例如两个 `join`）、导入与可见性、稳定 ABI
   给运行时模块导出符号。
3. **标准库基础**：Unicode 文本 + builder、动态 Vec/Map/Set/Deque、迭代器/算法、
   Reader/Writer/缓冲流、路径/文件系统元数据、错误类型、时间/日历、随机/哈希。
4. **系统库**：TCP/UDP/DNS/地址/超时/取消，随后 TLS/HTTP；证书校验不能省略。
   这些网络逻辑应写在 Vela 运行时/标准库之上，平台调用只是最小 FFI。
5. **生产横向层**：JSON/CSV/TOML、压缩、测试/日志、密码学库及明确的安全审计。

本文件是缺口清单和排序依据，不是“已覆盖所有库”的声明。
