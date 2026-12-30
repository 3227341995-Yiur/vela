# Vela stdlib 的 sys/PAL 与 FFI 边界审计（task-37）

本文记录 task-37 的真实结果：`library/std/src` 的 47 个散落 `unsafe extern c def` 已全部
收口到 `std.sys`，业务模块只调用 `std.sys` 的公开安全 API；同时给出逐符号审计、typed
handle / safe wrapper 设计、当前编译器的表达力阻塞、跨平台缺口和仍未解决项。**这不是
“FFI 已成熟”的声明**；能力/所有权仍是词法 `unsafe` 上下文加人工契约，见 §4、§6、§8。

基线：`main` **592cf6a**；工作分支 `team/ffi-sys`。本轮没有改 `compiler/**`、
`tools/check-repository.vel`、`docs/FFI_BOUNDARY.zh-CN.md`（arch-dev 并行修改），也没有
改 `vela.pkg`/`vela.lock`/`vela-pkg`：`std.*` 仍按现有标准库规则解析，不引入 Cargo 命名或
工具。

### 状态更新（main `6590f11`，2026-12-30；safe-refs 第二切片 + 缓存 + size 档 + 脚本源码减半）

task-37 已合并入 main（`765ebc9`），本文件是当时 `592cf6a` 基线的 task-37 审计记录；
以下为当前树状态，旧段落的 460/0、51,229,561、487/0 等数字保留为当时的历史验证
（task-37、llvm-abi、safety-api）：

- **std 侧**：47 个 `unsafe extern c def` 全部在
  `library/std/src/sys/windows.vel`（mem 15、net 18、sync 9、thread 3、fs 2）；
  `sys/mod.vel` 是 typed PAL 门面；业务模块 0 extern。`std.sys` 仍是 std 模块
  （非独立 `vela.pkg` 包），平台仍 Windows-only，能力仍是词法 `unsafe` + 人工
  契约。**safety-api（`7ea5821`）之后**：`std.mem` 的 `block/release/load_i64/
  store_i64/load_byte/store_byte/copy/fill` 与对应 8 个 `std.sys.mem_*` 是
  `unsafe def`；`std.bytes` 的 `text_at/store_text/load_u8/store_u8/append_bytes`
  是 `unsafe def`、`Buffer` 加私有 token 变 move-only；`std.sync` 的 `Channel`
  是不透明 typed handle（私有 int raw、无安全构造/codec、invalid 安全返回错误），
  `channel_to_word/from_word`、mutex/condvar codec、`channel_free/mutex_free/
  condvar_free`、`mutex_unlock`、`condvar_wait`、`thread.join`、`net.shutdown`
  为 `unsafe def`，`mutex_lock`/wake/`spawn`/`close_socket` 仍安全。业务模块
  不再宣称“无 unsafe”（受限入口内有 `unsafe { }`），但 extern 仍只在
  `sys/windows.vel`。unsafe 内部仍无运行期边界/悬垂/double-free/数据竞争检查。
- **当前 std 缺口/任务指向**：`Mutex`/`Condvar`/`Channel`/`Thread` 仍是 Copy 值、
  无 RAII/Drop/guard、无 `Mutex<T>`+poisoning、无 Send/Sync、无泛型
  `Sender[T]`/`Receiver[T]`、`std.thread` 仍只有 `(int) -> None` 单字入口、
  typed handle 不能安全跨线程、无 typed thread spawn、无 M:N → **task-38 未完成**。
  内存安全：安全引用第一切片（`c79dbc7`）与第二切片（`de21926`）已合入——已有
  `&T`/`&mut T`、`&place`/`&mut place`、`*r` 读/写、函数参数引用、保守词法借用
  检查、`&T` Copy/`&mut T` move-only、解释器 `interp_ref.vel` + LLVM 双路径、
  返回引用+单输入生命周期省略、`&*r`/`&mut *r` 重借用、`*r += v`、通过引用调
  方法，11 run + 42 refuse；typed raw
  pointers 已全 pointee（ptr-model）但无 provenance，越界/悬垂/双重释放仍 UB
  未检测；仍缺 NLL/显式生命周期参数（`'a`）、多输入引用消歧、引用字段/struct/
  enum/数组/闭包/全局聚合、方法返回引用、引用与 raw
  pointer/FFI 转换、Send/Sync/async 引用、`Drop`/部分移动、provenance/边界/UB
  检测、数组/`str`/`bytes` 切片视图（只有 `str` 的 `s[a:b]`/`s[a:]`）；借用是
  根绑定粒度（`&mut s.a` 与 `&s.b` 冲突）→ **task-25 仍 in_progress/未完成**；
  安全引用仍保守，不可宣称比 Rust 安全。
  task-39 第一切片（`2581dd1`）已落地 encoding/str/path 线性化（8 KiB encoding
  651.2 MB/385ms → 2.68 MB/17ms；新 100 KiB 42ms/8.5MB；旧 base64 100 KiB 理论
  8.89GB）；仍开放 runtime `ll_concat_into` malloc 不释放/arena 回收、std 其他
  O(n log n) 复制、分配统计/上限/OOM、compiler 内部拼接热点。task-40 完整语言
  设计基线已交付（`7a21b21`：11 域 241 条机制、P0 42/P1 140/P2 59、19 个提案）；
  宏/注解/cfg/const eval/`import *`/re-export/分组导入/`pub(crate)`/模块接口/
  prelude/完整 trait/切片等仍是结构性空白（未实现）。
- **编译器侧（当前，I-06/I-07 第一切片，`team/llvm-abi`；LLVM-C 现为 129）**：
  `compiler/pkgs/llvm_sys`
  （新包，零依赖）`src/llvm_sys.vel`：12 个 opaque 句柄类型 + 129 个**私有**
  `unsafe extern c def`（LLVM 23.1.1 头文件逐项核对；旧文档 130/123 有误；llvm-abi
  时 125，size 档为 `iroutliner` 新增 `LLVMGetFirstFunction`/`LLVMGetNextFunction`/
  `LLVMCountBasicBlocks`/`LLVMGetValueName2` 后为 129）+ 129 个
  typed `pub unsafe def llvm_c_*` 包装（句柄/指针/C 字符串/out 参数全部 typed：
  `*mut T`/`*const T`/`*const u8`/`*mut u8`/`*mut *mut T`）；`src/vela_mem.vel`
  单独放 7 个 `vela_*` 原始内存 helper（`vela_mem_*` 包装，仍是 int 地址，非
  LLVM-C）。`compiler/pkgs/llvm_shim`（依赖 `llvm_sys`）：`llvm_shim.vel` +
  `shim_helpers.vel`（92 个 `unsafe def vshim_*`，87 个 `pub`）+ `abi_bridge.vel`
  （内部 int 句柄 ↔ typed 句柄的唯一转换层，`sh_llvm_c_*` 129 个 + `sh_out_int`）；
  driver 另有 1 个私有 `_exit` extern。`llvm_shim`/`llvm_backend`/其它包 0 个 raw
  extern；`llvm_backend` 不依赖/不导入 `llvm_sys`（DAG：`llvm_backend -> llvm_shim
  -> llvm_sys`）。多文件程序中非 `pub` raw extern 按模块私有
  （`name$<file>`，后端发符号时擦除后缀），不能被其它模块 import 或裸名调用。
  剩余 FFI 债：`llvm_shim` 内部 int 句柄表/状态块、`abi_bridge.vel` 的 int 桥、
  7 个 `vela_mem_*`、`std.sys` 的 47 个 x64 int 指针 extern、`usize`/`size_t`/
  `intptr_t` 等平台宽度类型与跨平台（I-06 完整内部 handle/所有权与 I-07 未完成）。
- **当前门禁（main `6590f11`，2026-12-30；safe-refs 第二切片 + 缓存 + size 档 + 脚本源码减半）**：
  fixpoint **54,736,467 bytes identical**（比较两代默认 O2 IR）；完整测试
  **570 passed / 0 failed**（570 checks，1,010 captures，含 `selfhost_fixpoint`；
  引用用例 11 run + 42 refuse），真实全量两次 570/0；`checkrepo` ok，
  **1,281 tracked files**；seed **1,767,303 字节**（SHA-256
  `DE0CFCD8C6CCA5795E78EEC64481C617B48C74407267211E2D5F3FD21D217D4D`），解压
  `build/vela.exe` **4,976,128 字节**（SHA-256
  `D2DDA0D37EBD3BACDAA2E45DDFD20D692F87B934FE41CDEC17DB76A2627E57E5`），
  inflate/repack 往返哈希一致、稳态重生成可复现。历史门禁：task-37/2d84e00 为
  462/0（870 captures）、fixpoint 51,378,068、1,056 tracked、seed 2,564,457；
  llvm-abi 联合树为 487/0（904 captures）、fixpoint 52,067,667、1,114 tracked、
  seed 2,593,107；safety-api 为 517/0（935 captures）；safe-refs 第一切片为
  546/0、974 captures、fixpoint 54,242,435、seed 2,693,851。详见
  `docs/COMPILER_ARCHITECTURE.zh-CN.md` 文末附录与 `docs/ROADMAP.zh-CN.md` 第 0 节。

### safety-api 第一切片（branch `team/safety-api`，基于 main `cb7bb13`，2026-12-30）

本轮只诚实收紧安全边界：让安全代码不能通过裸地址/可伪造句柄 API 触发未检查的
UB，并用正反用例固定住。它**不是** task-38 的 RAII/Send-Sync/泛型通道/typed
thread spawn 重做，unsafe 内部仍没有运行时检查。未改 `compiler/**`、`tools/**`、
`compiler/bootstrap`；只改 `library/std/src/**`、`tests/**`、`examples/**` 与本组
文档。

§0–§9 是 task-37 的历史审计；其中“业务模块 0 unsafe”“`std.mem` 是安全 raw-address
API”“channel 是 `int` token”“公开安全 `to_word/from_word`”等句子已被本切片取代，
以下面的更新与 §4.5、§4.6、§11 为准。

- **`std.mem`**：`block`/`release`/`load_i64`/`store_i64`/`load_byte`/`store_byte`/
  `copy`/`fill` 改为 `pub unsafe def`（函数体仍只调 `std.sys` 的包装，模块 0
  `extern c`）。typed `alloc_int/alloc_u8/alloc_i32/alloc_float`、`null_*` 保持安全：
  产出指针值本身不产生 UB，load/store/offset/ptr_to_int/ptr_free 仍需 `unsafe`。
- **`std.sys`**：8 个 `mem_*` 裸地址包装同步改为 `pub unsafe def`，安全代码不能绕过
  `std.mem` 直接调 `std.sys.mem_load_i64(1, 0)`；sys 内部使用它们的网络/同步辅助
  函数在自身包装体内的 `unsafe { ... }` 块中调用。`sys.shutdown`（释放 WSADATA
  堆块、第二次调用即 double free）也改为 `pub unsafe def`。
- **`std.sys` 句柄边界**：`mutex_unlock`/`mutex_free`/`condvar_free`/`condvar_wait`、
  `mutex_to_word`/`mutex_from_word`/`condvar_to_word`/`condvar_from_word` 和
  `thread_join` 改为 `pub unsafe def`。`mutex_lock`（只会成功或安全阻塞）、
  `condvar_wake_one/all`、`thread_spawn`、typed alloc/null 仍安全。
- **`std.bytes`**：借用区域入口 `text_at`/`store_text`/`load_u8`/`store_u8` 与
  `append_bytes` 改为 `unsafe def`；`append_bytes` 从 `Buffer` 方法改为顶层
  `bytes.append_bytes(b, address, count)`（本编译器方法不能是 `unsafe def`）。
  `Buffer` 增加私有 `token` 字段成为 move-only，旧“复制 struct 后双释放”的安全
  代码路径被所有权检查拒绝；`Buffer` 方法仍在内部 `unsafe { }` 中访问自己的块。
- **`std.sync`**：channel 句柄从 `int` token 改为不透明 typed `Channel { raw: int }`
  （字段私有、无安全构造/word codec）：`channel_new(capacity) -> Channel`，所有
  `channel_*` 接受 `Channel`，invalid（raw 0）返回
  `SendInvalid`/`RecvInvalid`/False/-1 且不解引用；`channel_to_word`/
  `channel_from_word`、`channel_free`、`mutex_unlock`、`condvar_wait`、
  `mutex_free`、`condvar_free` 和四个锁/条件变量 codec 均为 `pub unsafe def` 并
  写清前置条件。`channel_valid` 为安全谓词。
- **`std.thread`**：`join` 改为 `unsafe def`（第一次成功 join 关闭 OS 句柄；`Thread`
  是 Copy，重复 join/复制副本是未检查的句柄消费）；`spawn(entry: (int) -> None,
  arg: int)` 仍是安全单字入口，worker 在 `unsafe` 块中用 codec 还原 typed 句柄。
  `Thread` 仍 Copy typed handle、无公开 word codec、无 Send/Sync。
- **`std.net`**：`shutdown` 改为 `unsafe def`（释放 WSADATA 块，一次 `startup` 只
  能 shutdown 一次）；`close_socket` 保持安全（重复 close 由 Winsock 报错，非堆 UB）。
- **一个实测的既有语义/实现要点**：本仓库 `defer` 是函数级（parser 把函数体内
  `defer` 挂到每个 `return`，不是执行到才注册）。`std.sync` 因此把 channel 解锁
  注册在函数开头并用 `locked` 布尔守卫；否则 invalid/锁失败提前返回会在未初始化
  `m` 上执行 unlock（旧 `int` 句柄 `ch==0` 路径即潜伏此问题）。`sync_typed_channel`
  实测 invalid Channel 的安全语义。

门禁结果（本分支最终全量见 §11）：新增原生正例 `sync_typed_channel`、`ok`
`mem_typed_alloc_safe`、28 个 refuse 用例（mem 8 个裸地址入口与 sys 绕过、bytes
2 个借用入口与 Buffer 复制、sync 四个 codec、channel codec/free/构造/int 实参、
mutex/condvar free/unlock/wait、net.shutdown、thread.join）。

## 0. 一句话结论

- **迁移前**：业务模块 `net` 18、`mem` 15、`sync` 9、`thread` 3、`fs` 2，共 **47** 个
  `unsafe extern c def`，`std.sys` 不存在。
- **迁移后**：`library/std/src/sys/windows.vel` 47 个，`sys/mod.vel` 0 个，
  `net`/`mem`/`sync`/`thread`/`fs` 及其它所有非 `sys` 模块 **0** 个；业务模块也没有
  `unsafe { ... }`/`unsafe def`/`unsafe extern c def`，只调用 `std.sys` 的公开函数。
- 新增 `std.sys`（`library/std/src/sys/mod.vel`）是安全、typed 的门面；新增
  `std.sys.windows`（`library/std/src/sys/windows.vel`）是唯一的原始 ABI 文件。
- `net`/`sync`/`thread` 的公共 API 句柄改为命名的 typed handle：
  `net.Socket`、`net.Startup`、`sync.Mutex`、`sync.Condvar`、`thread.Thread`；
  同步测试/示例中通过显式 `*_to_word`/`*_from_word` 跨越运行时的一字线程 trampoline。
  `std.mem` 的公开 API 按设计仍是 raw-address 底层（§4.5）；`std.sync` 的 channel
  句柄仍是 `int`（它是 Vela 堆记录 token，不是 OS 句柄）。两者都已给出边界定义。
- 验证见 §9：全量 `tests/run.ps1 -Quiet` **460 passed / 0 failed / 868 captures**，
  checkrepo ok，fixpoint 保持 **51,229,561** 字节（未改编译器源）。

## 1. 边界结构与加载方式

```text
library/std/src/
  sys/
    mod.vel        # 公开、安全、typed 的 PAL 门面；没有 extern 声明、没有原始 ABI 常量
    windows.vel    # 唯一原始 ABI 层：47 个 unsafe extern c def + 私有 win_* unsafe bridge
  net/mod.vel      # 业务/适配层：只调用 std.sys；无 extern、无 unsafe
  mem/mod.vel      # std.mem raw-address 底层：只调用 std.sys；无 extern、无 unsafe
  sync/mod.vel     # 业务层：typed Mutex/Condvar + 原 channel；只调用 std.sys；无 unsafe
  thread/mod.vel   # 业务层：typed Thread；只调用 std.sys；无 unsafe
  fs/mod.vel       # 业务层：只调用 std.sys；无 extern、无 unsafe
```

- 解析规则沿用现有 `std.*` 规则（`compiler/pkgs/driver/src/driver.vel` 的 `module_path`）：
  `std.sys` → `<std-root>/sys/mod.vel`；`std.sys.windows` → `<std-root>/sys/windows.vel`。
  业务模块 `import std.sys as sys`（函数），并用 **`from std.sys import ...`** 导入跨模块
  使用到的 struct 类型（原因见 §6.1）。不需要为 `sys` 新增包清单；`library/std/src/sys/` 是
  标准库模块目录，不是独立包，命名全部是 Vela 自己的规则。
- 依赖方向是单向的：`business → sys → sys.windows`；`sys` 只依赖 `std.str`
  （`str.byte_of` 用于把收到的字节组装成 `str`），不依赖 `std.mem`/`std.bytes`，避免
  `bytes → mem → sys → bytes` 的环。`sys/mod.vel` 里有一份私有的平衡切分 `bytes_text`
  （等价于 `bytes.text_at`），这是为避免环而保留的小段重复代码。
- 原始声明在 `sys/windows.vel` 中是**私有**的：其它模块即使 import `std.sys.windows`
  也写不出 `vela_alloc(...)`/`socket(...)` 的直接调用；能调用的只有 `pub unsafe def win_*`
  bridge，而 `unsafe def` 仍被检查器要求在 unsafe 上下文里调用。也就是说，桥本身不增加
  安全能力，只是把 ABI 形状集中在一处。真正的能力边界仍是 §6 的“unsafe 是词法上下文”。

## 2. `unsafe extern c def` 计数与模块分布

统计命令（只数声明行；注释中的字样已避免，避免 grep 计数虚高）：

```powershell
Get-ChildItem library/std/src -Recurse -Filter *.vel |
  Select-String -Pattern '^\s*unsafe extern c def ' |
  Group-Object Path | ForEach-Object { "$($_.Name): $($_.Count)" }
```

| 模块 / 文件 | 迁移前 | 迁移后 | 迁移后内容 |
|---|---:|---:|---|
| `library/std/src/net/mod.vel` | 18 | 0 | 无 extern、无 unsafe；映射 `std.sys` 结果为公开 `...Result` 枚举 |
| `library/std/src/mem/mod.vel` | 15 | 0 | 无 extern、无 unsafe；raw-address 公开 API 转发到 `std.sys` 内存包装 |
| `library/std/src/sync/mod.vel` | 9 | 0 | 无 extern、无 unsafe；typed `Mutex`/`Condvar` + 原 channel 语义 |
| `library/std/src/thread/mod.vel` | 3 | 0 | 无 extern、无 unsafe；typed `Thread` |
| `library/std/src/fs/mod.vel` | 2 | 0 | 无 extern、无 unsafe；`remove`/`rename` 转发到 `std.sys` |
| `library/std/src/sys/windows.vel` | 0 | **47** | 47 个原始声明 + 私有 `win_*` unsafe bridge |
| `library/std/src/sys/mod.vel` | 0 | 0 | 安全 typed 门面、outcome struct、常量与布局 |
| **合计** | **47** | **47** | 47 个全部且仅在 `sys/windows.vel` |

迁移后 `net`/`sync`/`thread`/`fs` 的公共函数签名（除 typed handle 外）与返回/错误语义保持
不变；`mem` 的公开 API 未变（仍是 `int` 地址 API）。为迁移 7 个测试（4 个 net、3 个
sync）与 `examples/thread.vel` 的句柄初始化/数组类型，同步更新了：
`tests/cases/core/{net_dns_local,net_tcp_loopback,net_tcp_timeout,net_udp_loopback,sync_channel_close,sync_channel_mpmc,sync_condvar}.vel`、
`examples/thread.vel`；示例输出/golden 未变。

## 3. 外部入口审计表（47 个符号）

列含义：**原模块/调用者** = 迁移前声明在哪个业务模块、谁调用；**ABI** = 实际外部接口所属；
**ABI 参数/句柄** = 进入 extern 边界的机器层形状；**safe wrapper** = `std.sys` 中负责检查、
错误映射和所有权的公开函数（业务层只调它）；**错误/所有权** = 失败值与资源释放责任；
**unsafe 原因/平台限制** = 为什么仍要 unsafe、当前平台假设。全部桥在
`sys/windows.vel` 的 `win_*` `unsafe def` 中，extern 本身不对外可见。

### 3.1 原始内存与 typed 指针（15 个：原 `mem`）

| 符号（ABI 原型） | 原模块/调用者 | ABI | ABI 参数/句柄 | safe wrapper | 错误/所有权 | unsafe 原因/平台限制 |
|---|---|---|---|---|---|---|
| `vela_alloc(n: int) -> int` | `mem.block` | 运行期 helper：UCRT `malloc` | `n` 字节数；返回裸地址 `int` | `sys.mem_alloc(n) -> int` | 调用者拥有块并用 `mem_release` 释放一次；`n <= 0` 或分配失败返回 0；失败不泄漏 | extern 调用 + 裸地址；UCRT，Windows x64 |
| `vela_release(p: int) -> int` | `mem.release` | 运行期 helper：UCRT `free` | 地址 `int` | `sys.mem_release(p) -> bool` | `p == 0` 为 no-op 并答 True；正常 release 答 True；double-free/非分配地址是调用者 UB | 同上 |
| `vela_load_i64(p: int) -> int` | `mem.load_i64` | 运行期 helper：加载 i64 | 地址 `int` | `sys.mem_load_i64(p, offset) -> int` | 包装先拒绝 `p == 0` 或 `offset < 0`（答 0）；越界/悬垂仍是调用者 UB | 裸指针解引用；Windows x64 |
| `vela_store_i64(p: int, v: int) -> int` | `mem.store_i64` | 运行期 helper：存 i64 | 地址 `int`、值 `int` | `sys.mem_store_i64(p, offset, v) -> bool` | 同上，拒绝时答 False；成功答 True | 同上 |
| `vela_load_u8(p: int) -> int` | `mem.load_byte` | 运行期 helper：加载 u8 | 地址 `int` | `sys.mem_load_byte(p, offset) -> int` | 拒绝答 0；越界是调用者 UB；返回字节 0..255 | 同上 |
| `vela_store_u8(p: int, v: int) -> int` | `mem.store_byte` | 运行期 helper：存 u8 | 地址 `int`、值 `int` 取低 8 位 | `sys.mem_store_byte(p, offset, v) -> bool` | 拒绝答 False；成功答 True | 同上 |
| `vela_copy(dst: int, src: int, n: int) -> int` | `mem.copy` | 运行期 helper：UCRT `memmove` | 目的/源裸地址、字节数 | `sys.mem_copy(dst, src, n) -> int` | 任一侧为 0 或 `n <= 0` 答 0；否则 memmove 并答 `dst`（允许重叠） | 裸地址 + UCRT；Windows x64 |
| `vela_ptr_alloc_int(n: int) -> *mut int` | `mem.alloc_int` | 运行期 helper：UCRT `malloc(n*8)` | 元素数 `int`；返回 typed `*mut int` | `sys.ptr_alloc_int(n) -> *mut int` | 调用者拥有块；`n <= 0` 返回 typed null；无 typed free（用 `ptr_to_int` + `mem_release`） | extern 调用；只支持标量 pointee |
| `vela_ptr_alloc_u8(n: int) -> *mut u8` | `mem.alloc_u8` | 同上，元素大小 1 | 同上 | `sys.ptr_alloc_u8(n) -> *mut u8` | 同上 | 同上 |
| `vela_ptr_alloc_i32(n: int) -> *mut i32` | `mem.alloc_i32` | 同上，元素大小 4 | 同上 | `sys.ptr_alloc_i32(n) -> *mut i32` | 同上 | 同上 |
| `vela_ptr_alloc_float(n: int) -> *mut float` | `mem.alloc_float` | 同上，元素大小 8 | 同上 | `sys.ptr_alloc_float(n) -> *mut float` | 同上 | 同上 |
| `vela_ptr_null_int() -> *const int` | `mem.null_int` | 运行期 helper：inttoptr 0 | 无；返回 typed null | `sys.ptr_null_int() -> *const int` | 无失败、无所有权；null 指针 | extern 调用；typed ABI |
| `vela_ptr_null_u8() -> *const u8` | `mem.null_u8` | 同上 | 同上 | `sys.ptr_null_u8() -> *const u8` | 同上 | 同上 |
| `vela_ptr_null_i32() -> *const i32` | `mem.null_i32` | 同上 | 同上 | `sys.ptr_null_i32() -> *const i32` | 同上 | 同上 |
| `vela_ptr_null_float() -> *const float` | `mem.null_float` | 同上 | 同上 | `sys.ptr_null_float() -> *const float` | 同上 | 同上 |

这些符号由 LLVM 后端按程序生成（`compiler/pkgs/llvm_backend/src/rt_io_os.vel` 的
`ll_mem_helper_body`/`ll_ptr_alloc_body`/`ll_ptr_null_body`），不再是旧 C runtime 导出；对
Vela 来说仍是 `extern c` 边界。`mem` 的公开 `int` 地址 API 是 §4.5 的显式例外，不声称是
typed 内存安全。

### 3.2 同步（9 个：原 `sync`）

| 符号 | 原模块/调用者 | ABI | ABI 参数/句柄 | safe wrapper | 错误/所有权 | unsafe 原因/平台限制 |
|---|---|---|---|---|---|---|
| `vela_lock_new() -> int` | `sync.mutex_new` | 运行期 helper：Win32 SRWLOCK + UCRT malloc | 返回句柄字 `int`（0 = 失败） | `sys.mutex_new() -> MutexHandle` | 0 表示分配失败；调用者拥有，全部使用者退出后 `mutex_free` 一次；不引用计数 | extern + OS 句柄；Win32 x64 |
| `vela_lock_enter(lock: int) -> int` | `sync.mutex_lock` | 同上：AcquireSRWLockExclusive | 句柄字 `int` | `sys.mutex_lock(MutexHandle) -> bool` | 0/无效句柄答 False（helper 对 0 不调用 OS）；不可重入；调用者须按契约加锁/解锁 | OS 锁调用；Win32 x64 |
| `vela_lock_leave(lock: int) -> int` | `sync.mutex_unlock` | 同上：ReleaseSRWLockExclusive | 句柄字 `int` | `sys.mutex_unlock(MutexHandle) -> bool` | 0/无效句柄答 False；未持有而释放是调用者 bug | 同上 |
| `vela_lock_free(lock: int) -> int` | `sync.mutex_free` | 同上：free | 句柄字 `int` | `sys.mutex_free(MutexHandle) -> bool` | 0 答 False；释放堆块；仍有等待者/使用者时是调用者 UB；double-free 不检测 | 同上 |
| `vela_cond_new() -> int` | `sync.condvar_new` | 运行期 helper：CONDITION_VARIABLE + UCRT malloc | 返回句柄字 `int`（0 = 失败） | `sys.condvar_new() -> CondvarHandle` | 分配失败 0；调用者拥有，`condvar_free` 一次 | extern + OS 句柄；Win32 x64 |
| `vela_cond_free(cond: int) -> int` | `sync.condvar_free` | 同上：free | 句柄字 `int` | `sys.condvar_free(CondvarHandle) -> bool` | 0 答 False；有等待者时释放是调用者 UB | 同上 |
| `vela_cond_wait(cond: int, lock: int) -> int` | `sync.condvar_wait` | 同上：SleepConditionVariableSRW(INFINITE, 0) | 条件变量字、锁字 | `sys.condvar_wait(CondvarHandle, MutexHandle) -> bool` | 任一句柄 0 答 False；等待时释放锁、返回前重新获取；允许虚假唤醒；无超时 | OS 等待调用；Win32 x64 |
| `vela_cond_wake_one(cond: int) -> int` | `sync.condvar_wake_one` | 同上：WakeConditionVariable | 条件变量字 | `sys.condvar_wake_one(CondvarHandle) -> bool` | 0 答 False；通知是提示，无等待者时不记忆 | 同上 |
| `vela_cond_wake_all(cond: int) -> int` | `sync.condvar_wake_all` | 同上：WakeAllConditionVariable | 条件变量字 | `sys.condvar_wake_all(CondvarHandle) -> bool` | 0 答 False；同上 | 同上 |

### 3.3 线程（3 个：原 `thread`）

| 符号 | 原模块/调用者 | ABI | ABI 参数/句柄 | safe wrapper | 错误/所有权 | unsafe 原因/平台限制 |
|---|---|---|---|---|---|---|
| `vela_thread_spawn(fn: int, arg: int) -> int` | `thread.spawn` | 运行期 helper：Win32 `CreateThread` + UCRT malloc/free | 入口函数字 `int`（Vela 函数值）、一个字参数；返回线程句柄字 | `sys.thread_spawn(entry: (int) -> None, arg: int) -> ThreadHandle` | 入口必须是非捕获的具名顶层函数（捕获 lambda 的入口字为 0，会失败/不可用）；trampoline 记录 16 字节由 worker 释放，CreateThread 失败时立即释放并返回 0；成功句柄由调用者 `thread_join` | extern + 回调 ABI + OS 句柄；Win32 x64 |
| `vela_thread_join(handle: int) -> int` | `thread.join` | 运行期 helper：`WaitForSingleObject(INFINITE)` + `CloseHandle` | 线程句柄字 | `sys.thread_join(ThreadHandle) -> bool` | 0 或已消费/无效句柄答 False；成功等待并关闭句柄答 True；重复 join 不检测为错误而由 OS 失败；阻塞、无超时/取消 | 同上 |
| `vela_cpu_count() -> int` | `thread.cpus` | 运行期 helper：`GetSystemInfo` | 无；返回逻辑处理器数 | `sys.cpu_count() -> int` | 无失败、无资源；返回 `dwNumberOfProcessors` | 同上 |

### 3.4 文件（2 个：原 `fs`）

| 符号 | 原模块/调用者 | ABI | ABI 参数/句柄 | safe wrapper | 错误/所有权 | unsafe 原因/平台限制 |
|---|---|---|---|---|---|---|
| `vela_llvm_file_remove(path: str) -> int` | `fs.remove` | 运行期 helper：Win32 `RemoveDirectoryA`/`DeleteFileA` | C 字符串路径（Vela `str` 的字节指针） | `sys.file_remove(path) -> bool` | 空串或含 NUL 路径在 wrapper 先行拒绝答 False；只删文件或空目录；不存在/非空答 False；不分配、不持有资源 | extern + 路径 C 字符串；只走 ANSI `*A` API（非 Unicode 编码依赖系统代码页），Windows x64 |
| `vela_llvm_file_rename(from: str, to: str) -> int` | `fs.rename` | 运行期 helper：Win32 `MoveFileExA`（flags 0） | 两个 C 字符串路径 | `sys.file_rename(from, to) -> bool` | 任一为空或含 NUL 先拒绝；目标存在时失败答 False（不静默覆盖）；不分配、不持有资源 | 同上；ANSI 路径与同卷/跨卷语义由 Win32 决定 |

`fs.listing`/`names_of`/`count`/`contains` 不经 extern c：它们仍通过 `io.shell` 的
`cmd /c dir /b` + 临时文件 `read_text` 实现（原样保留，属于运行时/进程 builtin 的已知缺口，
不在 47 个符号之内）。

### 3.5 Winsock（18 个：原 `net`，ABI 均为 ws2_32）

| 符号 | 原模块/调用者 | ABI | ABI 参数/句柄 | safe wrapper | 错误/所有权 | unsafe 原因/平台限制 |
|---|---|---|---|---|---|---|
| `WSAStartup(version: i32, data: int) -> i32` | `net.startup` | Winsock `ws2_32` | `version=0x0202`；`data` 为 512 字节 WSADATA 裸块 | `sys.startup() -> StartupOutcome` | 先 `mem_alloc(512)`；非 0 返回码 → 释放块并 `StartupFailed(code)`；成功返回 `StartupHandle`（拥有 WSADATA 块，`shutdown` 释放）；分配失败 code=-1；每个进程/调用配对 | extern + 裸 WSADATA 块；Windows/Winsock |
| `WSACleanup() -> i32` | `net.shutdown` | Winsock `ws2_32` | 无 | `sys.shutdown(StartupHandle) -> int` | 无效/空句柄直接答 -1 不调用 OS；调用 WSACleanup 后释放 WSADATA 块并返回其原始 rc；之后再用该句柄是 UB | extern；Windows/Winsock，不能重复 shutdown |
| `WSAGetLastError() -> i32` | `net.last_error` 及所有失败路径 | Winsock `ws2_32` | 无 | `sys.last_error() -> int` / 私有 `last_error_i32()` | 线程局部最近错误；必须在失败的 OS 调用后、任何可能覆盖错误的 close/release 之前读取（各 wrapper 已这样做）；无所有权 | 读取 OS 线程错误状态；Windows/Winsock |
| `socket(af: i32, kind: i32, protocol: i32) -> int` | `net.make_socket`/`make_udp_socket` → tcp/udp 打开路径 | Winsock `ws2_32` | 常量 `AF_INET=2`、`SOCK_STREAM=1/IPPROTO_TCP=6` 或 `SOCK_DGRAM=2/IPPROTO_UDP=17`；返回 SOCKET 字或 -1 | 私有 `make_socket`/`make_udp_socket`，经 `sys.tcp_listen`/`sys.tcp_connect`/`sys.udp_bind` 使用 | -1 失败时读 `WSAGetLastError`；后续 bind/listen/connect 失败路径调用 `close_socket(SocketHandle(s))` 关闭并释放临时地址块 | extern + OS 句柄；Windows/Winsock |
| `connect(s: int, name: int, name_len: i32) -> i32` | `net.tcp_connect` | Winsock `ws2_32` | SOCKET 字、16 字节 sockaddr_in 地址、`name_len=16` | `sys.tcp_connect(address: str, port: int) -> SocketOutcome` | 端口越界/含 NUL 地址/`prepare_addr` 失败：10022；临时块分配失败 -1；失败读错误码后关闭刚创建的 socket 并释放块；成功返回 `SocketHandle`；blocking、无 connect 超时 | extern + 裸 sockaddr_in 布局；Windows/Winsock |
| `bind(s: int, name: int, name_len: i32) -> i32` | `net.tcp_listen`/`udp_bind` | Winsock `ws2_32` | SOCKET 字、16 字节 sockaddr_in、长度 16 | `sys.tcp_listen`/`sys.udp_bind`（`address, port[, backlog]`） | 参数越界/地址无效 10022；失败读 WSA 错误后关闭 socket、释放地址块；成功返回 `SocketHandle`；TCP listen 路径还要 `listen` | extern + 裸地址；Windows/Winsock |
| `listen(s: int, backlog: i32) -> i32` | `net.tcp_listen` | Winsock `ws2_32` | SOCKET 字、backlog（1..2147483647） | `sys.tcp_listen` | 失败读 WSA 错误后关闭 socket、释放地址块；成功返回监听 `SocketHandle` | extern；Windows/Winsock |
| `accept(s: int, name: int, name_len: int) -> int` | `net.tcp_accept` | Winsock `ws2_32` | SOCKET 字；`name=0`、`name_len=0`（不使用对端地址） | `sys.tcp_accept(SocketHandle) -> SocketOutcome` | 失败返回 `SocketFailed(WSAGetLastError())`（无效句柄也由 OS 拒绝）；成功返回新 `SocketHandle`，不复制监听句柄所有权；阻塞 | extern + OS 句柄；Windows/Winsock |
| `getsockname(s: int, name: int, name_len: int) -> i32` | `net.local_port` | Winsock `ws2_32` | SOCKET 字、16 字节地址块、8 字节长度块（初值 16） | `sys.local_port(SocketHandle) -> int` | 无效 sentinel 直接 -1；分配失败/失败答 -1 并释放全部临时块；成功读取 `sockaddr_in` 端口字节（host order）并释放块 | extern + 裸地址；Windows/Winsock |
| `closesocket(s: int) -> i32` | `net.close_socket`、各失败清理路径 | Winsock `ws2_32` | SOCKET 字 | `sys.close_socket(SocketHandle) -> int` | 无效 sentinel（-1）答 -1 不调用 OS；否则调用 closesocket 并返回原始 rc；关闭后句柄不可再用（use-after-close 无检测）；不负责 WSACleanup | extern + OS 句柄；Windows/Winsock |
| `send(s: int, buf: str, length: i32, flags: i32) -> i32` | `net.send_text` | Winsock `ws2_32` | SOCKET 字、payload 字节指针（`str` 按数据地址传）、长度、flags 0 | `sys.send_text(SocketHandle, text) -> SendOutcome` | `len > i32 上限` 或无效句柄 → 10022；负 rc 读 WSA 错误；否则 `Sent(rc)`（可能是短写，调用者判定）；payload 按长度传，允许 NUL；不拥有 socket | extern + 字节指针；Windows/Winsock |
| `recv(s: int, buf: int, length: i32, flags: i32) -> i32` | `net.recv_text` | Winsock `ws2_32` | SOCKET 字、临时 buffer 裸地址、容量、flags 0 | `sys.recv_text(SocketHandle, capacity) -> RecvOutcome` | 无效句柄/容量不在 1..i32 上限 → 10022；分配失败 -1；rc < 0 读 WSA 错误；rc == 0 为 `PeerClosed`；成功把字节（含任意二进制）转 `str`；所有路径释放 buffer；不拥有 socket | extern + 裸 buffer；Windows/Winsock，阻塞读 |
| `sendto(s: int, buf: str, length: i32, flags: i32, to: int, to_len: i32) -> i32` | `net.udp_send_to` | Winsock `ws2_32` | SOCKET 字、payload 地址/长度、flags 0、16 字节目标 sockaddr_in、to_len=16 | `sys.udp_send_to(SocketHandle, text, address, port) -> SendOutcome` | 端口/长度/地址无效 10022；分配失败 -1；失败读 WSA 错误后释放地址块；成功 `Sent(rc)`，临时块释放；payload 允许 NUL | extern + 裸地址；Windows/Winsock |
| `recvfrom(s: int, buf: int, length: i32, flags: i32, from: int, from_len: int) -> i32` | `net.udp_recv_from` | Winsock `ws2_32` | SOCKET 字、buffer 裸地址、容量、flags 0、16 字节 from 块、8 字节长度块 | `sys.udp_recv_from(SocketHandle, capacity) -> UdpRecvOutcome` | 无效/容量 → 10022；分配失败 -1；`store_i64` 失败 -1；失败读 WSA 错误；0 长度数据报合法返回 `UdpReceived("", host, port)`；成功把 from 的字节转 host/port；所有路径释放临时块 | extern + 裸地址；Windows/Winsock，阻塞读 |
| `setsockopt(s: int, level: i32, optname: i32, optval: int, optlen: i32) -> i32` | `net.set_timeout_option` → `set_recv_timeout`/`set_send_timeout` | Winsock `ws2_32` | SOCKET 字、`level=SOL_SOCKET(0xffff)`、选项 `SO_RCVTIMEO=0x1006`/`SO_SNDTIMEO=0x1005`、4 字节 DWORD 毫秒值、optlen=4 | `sys.set_recv_timeout`/`sys.set_send_timeout(SocketHandle, milliseconds) -> TimeoutOutcome` | 无效句柄/ms 越界 → 10022；分配 8 字节块失败或写入失败 -1，块全部释放；失败读 WSA 错误；成功 `TimeoutSet`；0 禁用；只设置每 socket 超时，不是取消/连接超时 | extern + 裸选项值块；Windows/Winsock 选项编号/宽度专属 |
| `inet_pton(family: i32, text: str, out: int) -> i32` | `net.prepare_addr` | Winsock `ws2_32` | `family=AF_INET(2)`、地址文本 C 字符串、输出 4 字节地址（sockaddr_in+4） | 私有 `prepare_addr`（由 tcp_connect/tcp_listen/udp_bind/udp_send_to 前置调用） | 返回 1 成功，否则调用者返回 10022；含 NUL 的文本先在 wrapper 拒绝；不分配 | extern + C 字符串；Windows/Winsock（Vista+） |
| `getaddrinfo(name: str, service: int, hints: int, result: int) -> i32` | `net.resolve_ipv4` | Winsock `ws2_32` | 主机名 C 字符串、`service=0`（NULL）、48 字节 hints 块、8 字节结果指针块 | `sys.resolve_ipv4(name) -> ResolveOutcome` | 含 NUL 名字 10022；分配失败 -1；非 0 rc 释放块并返回 rc；成功读 `ADDRINFOA.ai_addr(+32)`、`sockaddr_in+4` 取 IPv4，失败/空结果路径 -1；`freeaddrinfo` 释放结果链；`hints/result` 块全路径释放；仅首个 IPv4，无 IPv6/服务/列表 | extern + 裸 ADDRINFOA 布局（Windows x64 偏移 32/40 硬编码）；Windows/Winsock |
| `freeaddrinfo(result: int) -> None` | `net.resolve_ipv4` | Winsock `ws2_32` | ADDRINFOA 链指针 | 私有调用，位于 `sys.resolve_ipv4` | 只释放 `getaddrinfo` 返回且 `ai != 0` 的链；`ai == 0` 时无可释放；不拥有其他资源 | extern；Windows/Winsock |

Winsock 的 `SOCKET`、`WSADATA`/`sockaddr_in`/`ADDRINFOA` 布局和常量都只在
`sys/mod.vel`/`sys/windows.vel` 中出现；业务 `net` 只做纯 Vela 的 `parse_ipv4`/
`format_ipv4`/`tcp_connect_host` 和结果枚举映射。

## 4. Typed handle 与 safe wrapper 设计

### 4.1 `std.sys` 的句柄类型

`sys/mod.vel` 定义 5 个公开但字段私有的 newtype：

| 类型 | 代表 | 无效 sentinel | 有效性问题 |
|---|---|---|---|
| `SocketHandle` | Winsock SOCKET（64-bit 字） | `no_socket()` = raw -1 | `sys.socket_valid` |
| `StartupHandle` | `WSAStartup` 返回的 WSADATA 存储 | `no_startup()` = raw 0 | `sys.startup_valid` |
| `MutexHandle` | Win32 SRWLOCK 堆块 | `no_mutex()` = raw 0 | `sys.mutex_valid` |
| `CondvarHandle` | Win32 CONDITION_VARIABLE 堆块 | `no_condvar()` = raw 0 | `sys.condvar_valid` |
| `ThreadHandle` | Win32 线程句柄 | `no_thread()` = raw 0 | `sys.thread_valid` |

- `raw: int` 字段只在 `std.sys` 内可读；外部不能直接构造，只能通过 `no_*`/返回值/显式
  `*_from_word` 得到。SOCKET/句柄按 x64 ABI 是 64 位字，所以机器层用 `int` 承载——这个
  细节停在 `std.sys` + `sys/windows.vel` 的 bridge 内。
- 等价于旧的 `s == -1`/`m == 0` 判断改为 `*_valid` 谓词，外部代码不需要看到机器字。
- 句柄是可拷贝的 `struct`（Vela 当前全部 struct 都是 Copy，没有数组字段），**不是线性/
  仿射类型**：复制不创建第二个资源，关闭/释放/join 仍由调用者恰好执行一次（§4.4、§6）。

### 4.2 业务层公开的 typed handle

业务模块用自己的命名类型包住 sys 句柄，公共 API 不暴露 `int` 句柄：

- `net.Socket { inner: SocketHandle }`、`net.Startup { inner: StartupHandle }`，由
  `net.startup`/`tcp_*`/`udp_*` 返回或在 `SocketResult.Opened`/`StartupResult.Started`
  中携带；`net.no_socket()`/`no_startup()` 提供初始化 sentinel。
- `sync.Mutex { inner: MutexHandle }`、`sync.Condvar { inner: CondvarHandle }`，
  `sync.mutex_new`/`condvar_new` 返回；`sync.channel_*` 不变。
- `thread.Thread { inner: ThreadHandle }`，`thread.spawn` 返回；`thread.join(Thread)`。
- 业务层内部构造 `sys.*Handle` 只在调用 sys 包装/读 outcome 字段处出现；用户代码只接触
  `net.Socket`/`sync.Mutex` 等命名类型（测试/示例已经这样使用）。
- 由于当前 LLVM 后端的限制（§6.1），业务模块必须用 `from std.sys import SocketHandle, ...`
  引入这些类型（不能写 `sys.SocketHandle`）；这是语法层的真实约束，不是设计上的偏好。
- `std.mem` 的公开 API 仍是 raw-address（见 §4.5），但已整体改为 `unsafe def`；
  `std.sync` 的 channel 现在是不透明 typed `Channel`（§4.6）。这是 safety-api
  第一切片的状态；完整所有权/RAII/Send-Sync 仍属 task-38。

### 4.3 safe wrapper 负责什么

`std.sys` 的每个公开函数是唯一调用 `win_*` bridge 的地方，`unsafe { ... }` 只包住
bridge 调用。包装负责：

1. **unsafe 上下文**：业务模块没有 `unsafe` 块；`unsafe` 只在 `sys/mod.vel` 的小块和
   `sys/windows.vel` 的 unsafe bridge 内。
2. **空值/长度/范围检查**：`p == 0`、`offset < 0`、`n <= 0`、容量范围、端口 0..65535、
   backlog 1..2147483647、毫秒 0..2147483647、空/NUL 路径或地址/主机名、无效 sentinel。
   其中 NULL/空路径的检查有些与运行期 helper 重复，但封装层显式承担“先拒绝再调用”。
3. **错误读取与映射**：失败后立即 `WSAGetLastError`（在 `close`/`release` 之前），再映射为
   `bool`、Wsend 错误码或 outcome struct；保留旧 API 的 10022/-1/WSA 错误码取值。
4. **所有权与清理**：
   - `startup` 拥有 512 字节 WSADATA 块；`shutdown` 调用 `WSACleanup` 后释放它；失败/
     无效句柄不释放两次；
   - `tcp_listen`/`tcp_connect`/`udp_bind` 在失败路径关闭刚创建的 socket 并释放地址块；
   - `recv_text`/`udp_recv_from`/`local_port`/`resolve_ipv4`/`set_timeout_option` 在每条
     返回路径释放临时块；`resolve_ipv4` 用 `freeaddrinfo` 释放 OS 分配的链；
   - `close_socket`/`mutex_free`/`condvar_free`/`thread_join` 在旧 API 相同的成功点释放
     OS 资源；调用者负责在释放前结束所有其他线程的使用。
5. **编码/字节**：收到的字节按 `str` 的字节序列原样组装（允许任意二进制和 NUL）；
   用作 C 字符串的路径/主机名拒绝含 NUL；`send`/`sendto` 的 payload 带长度、允许 NUL；
   地址文本只支持数字 IPv4，端口按网络字节序写入，读回按主机字节序。

### 4.4 明确不做的（诚实声明）

- 不阻止 use-after-close/free、double close/free、重复 join、把 `*_from_word` 的任意字当
  句柄；不阻止把 `Mutex` 复制给多个线程后一个释放而另一个仍用。
- 不做 `Send`/`Sync`、生命周期、独占别名检查；关闭前“所有使用者已退出”仍是调用者契约
  （与旧 API 相同，只是句柄类型名更清楚）。
- 不检查 `mem` 地址的边界/provenance；`std.mem` 的 raw 操作仍可能越界/悬垂。
- 不改变阻塞/超时/取消语义：OS 调用仍阻塞；`SO_RCVTIMEO`/`SO_SNDTIMEO` 仍是每 socket
  超时；`accept`/`connect` 无取消；线程/通道语义与旧实现相同。
- 不把 `run_command`/`read_text`/`write_text`/`env`/`now` 等语言 builtin 纳入 FFI 边界。

### 4.5 `std.mem` 的 raw-address API（safety-api 切片：unsafe 门禁）

`std.mem` 仍是 Vela 的 raw-memory 底层：`block/release/load_i64/store_i64/load_byte/
store_byte/copy/fill` 的参数与返回值就是裸地址 `int`。它们现在**全部是
`pub unsafe def`**：安全代码不能调用，检查器拒绝并提示需要 `unsafe { ... }` 或
`unsafe def`；调用者进入 unsafe 即承担合同——地址来自活着的分配、offset/size 在块内、
只释放一次、无并发 free/use、不与相关线程生命周期冲突。`std.sys` 的对应 `mem_*`
同为 `unsafe def`，所以不能绕过 `std.mem` 从安全代码调用 `sys.mem_load_i64(1, 0)`。

- 实现仍不包含 `unsafe extern c def`（`std.mem` 0 extern）；函数体只调 `std.sys`
  包装，null/长度/负偏移检查仍在 `std.sys`，`unsafe` 上下文由 `std.mem` 的
  `unsafe def` 提供。
- typed pointer 入口 `alloc_int/u8/i32/float`/`null_*` 在 `std.sys`/`std.mem` 仍安全：
  返回 `*mut T`/`*const T` 本身不产生 UB；`ptr_load/store/offset/ptr_to_int/
  ptr_free` 等原语仍只在 `unsafe` 中可用。
- 仍然没有 provenance/边界/typed free，unsafe 也不是运行时检查；`docs/MEMORY_MODEL.zh-CN.md`
  §7 的未解决项没有变化。

### 4.6 一字 trampoline codec 与 channel 句柄（safety-api 切片）

- 运行时线程入口 `(int) -> None` 只传一个机器字；`mutex_to_word/from_word`、
  `condvar_to_word/from_word` 以及 channel 的 `channel_to_word/from_word` 全部是
  `pub unsafe def`（`std.sys` 的四个锁 codec 同为 unsafe def）。它们只能由显式
  unsafe 的调用者用于把“仍活着、由对应 `*_to_word` 产出”的句柄带过入口；伪造字/
  悬垂字是调用者 UB。
- `sync.Channel { raw: int }` 字段私有、无安全构造或安全 word codec；`channel_new`
  是唯一安全构造，失败返回 invalid（raw=0，`channel_valid` 为 False）。所有
  `channel_send/try_send/recv/try_recv/close/is_closed/len` 接受 `Channel`，对 invalid
  返回 `SendInvalid`/`RecvInvalid`/False/-1，不访问内存；`channel_free` 为 unsafe def
  （调用者保证已关闭且无并发用户）。旧 `channel_send(1, 10)` 现在直接类型错误
  （`int` 不是 `Channel`），`sync.Channel(1)` 被私有字段构造检查拒绝。
- `thread.Thread` 可直接放进 `Array[thread.Thread, N]`，不需要 codec；测试/示例仍是
  这样。`Thread` 没有公开 word codec，`thread.spawn` 仍只接受 `(int) -> None` 与
  `arg: int`：worker 用 `unsafe` codec 还原 typed 句柄，或接收 `mem` 记录地址。
- channel 的堆记录仍是 `std.sync` 自己 `mem.block` 出来的 72 字节手工偏移布局，
  内部访问集中在 `sync/mod.vel` 的私有 `ch_*` 辅助与 `unsafe { }` 块，消息仍是一个
  64 位 `int` 词（不是泛型 `Channel[T]`）。RAII/Drop、`Send`/`Sync`、泛型通道、
  typed thread spawn、M:N 仍是 task-38。

## 5. 行为保持的证据面

- 公共返回/错误枚举与旧版逐项相同；`net` 的 `StartupResult`/`SocketResult`/
  `SendResult`/`RecvResult`/`UdpRecvResult`/`TimeoutResult`/`ResolveResult` 形状、错误
  码取值（10022、-1、WSA 错误码）与成功载荷语义不变；`sync.SendResult`/`RecvResult`、
  channel 状态机（容量/closed/唤醒/排队顺序）不变；`thread` 的 spawn/join/cpus 语义、
  `fs.remove/rename` 的 false 语义不变；`mem` 的公开 API 不变。
- 目标过滤验证：`net` 5/5（11 captures）、`sync` 15/15（含 sync_* 三个 native，30
  captures）、`thread_library` 1/1、`fs_library` 1/1 全部通过（编译路径）。
- 全量与 checkrepo/fixpoint 见 §9。

## 6. 语言/编译器表达力限制（实测阻塞，本轮未改 `compiler/**`）

以下不是猜测，而是用最小程序在当前 592cf6a 编译器上验证到的行为；它们限定了本轮能交付
的“typed handle 跨模块”形态。arch-dev 正在改编译器，若后续修好，可把本节的 workaround
收敛回更自然的形式（但 ABI/错误语义不变）。

1. **非根模块不能用 `import X as x` + `x.Type` 拼写跨模块 struct 类型**。
   `aa.H` 出现在非根模块的参数/返回/字段/局部变量时，检查器通过，但 LLVM 后端报
   `this parameter's type has no IR spelling` / `a struct field's type has no IR spelling,
   so this struct has no IR layout` / `the LLVM back end has no IR type for this value kind`。
   同一个类型改用 **`from X import H`**（无别名）后可以在非根模块参数/字段/局部和
   native 构建中使用；根模块直接 `x.Type` 可以。因此：
   - `sys` 的句柄类型命名为 `SocketHandle`/`StartupHandle`/`MutexHandle`/
     `CondvarHandle`/`ThreadHandle`，避免与业务层公开名 `Socket`/`Startup`/`Mutex`/
     `Condvar`/`Thread` 冲突；
   - 业务模块用 `from std.sys import ...Handle` 引入类型，用 `import std.sys as sys` 调
     函数；
   - `net` 的 outcome 类型也用 `from std.sys import ...Outcome` 引入（类型不能带别名，
     `from X import H as AH` 同样触发“no IR type for this value kind”的根模块路径）。
   这是当前后端的真实边界，不是 std 的长期设计；在编译器修好之前，额外加 wrapper 也只会
   再次触发。
2. **非根模块不能 `match` 导入模块的 enum variant**（`no variant named 'sys.X' in this
   program`），即使类型检查通过；根模块可以正常 match（既有 `net.Started` 等测试即如此）。
   同时 `Result[T, E]` 的 payload 是跨模块 struct 时被检查器/后端拒绝（`variant carries ?`/
   类型不作数）。因此 `std.sys` 的调用结果用 **public-field outcome struct**
   （`StartupOutcome`/`SocketOutcome`/`SendOutcome`/`RecvOutcome`/`UdpRecvOutcome`/
   `ResolveOutcome`/`TimeoutOutcome`）承载 `ok`/`code`/payload；业务模块读字段并构造自己的
   公开 enum（`net.StartupResult` 等），根程序继续 match 业务 enum。这是表示层 workaround，
   不是 ABI 设计；等编译器支持跨模块 enum/泛型 struct payload 后，可无损迁移回 enum/Result。
3. **`extern c` 的类型面仍不能表达 struct by value/回调/变参**：`sockaddr_in`、
   `ADDRINFOA`、`WSADATA` 只能通过裸地址和手写偏移（`+4`、`+32`、`+40`、16/48 字节块）
   构造；ABI 布局由 sys 的手写常量保证而非类型检查。`SOCKET`/句柄在 extern 声明里仍是
   `int`，`str` 作为 C 字符串/字节指针传入；这是 `sys/windows.vel` 里唯一保留的机器字
   细节，业务层和公共 API 看不到。
4. **句柄不是所有权类型**：没有 linear/affine/`Drop`、生命周期、`Send`/`Sync`、别名或
   double-free 检查；`unsafe def` 方法被 parser 拒绝，安全 wrapper 只能做成顶层函数。本轮
   的 typed handle 是“命名 + 私有字 + 集中检查”，不是所有权系统。
5. **函数值跨 C 边界**：线程入口只有具名顶层 `(int) -> None` 函数可跨 trampoline；捕获
   lambda 的入口字为 0；没有 unsafe lambda/回调 ABI 支持（沿用既有 `docs/LAMBDAS.md` 与
   `thread` 的限制）。
6. `std.sys` 本身是普通 std 模块（`sys/mod.vel` + `sys/windows.vel`），不是独立带清单的
   包；没有 target cfg/条件编译，不能在同一份源码里按平台选 `windows.vel`。

## 7. 跨平台缺口：Windows-only → Unix/macOS 需要什么

当前 `std.sys` 只实现 Windows x64（`sys/windows.vel` 的 47 个符号、Win32 常量/布局、UCRT
/ws2_32 链接假设）。要成为真正的跨平台 PAL，至少需要：

| 领域 | 现状（Windows） | Unix/macOS 需要的边界工作 |
|---|---|---|
| 平台选择 | 无 target cfg；只有 `sys/windows.vel` | Vela 级 target 常量/`cfg` 或包工具按目标选 `sys/windows.vel`/`sys/posix.vel`/`sys/macos.vel`；本仓库当前无此机制 |
| 内存 | 47 个中的 15 个由编译器生成 helper 调 UCRT `malloc/free/memmove` | helper 生成器按目标换 libc 符号/调用约定；或 sys 层显式绑定 libc；仍需保持 typed pointer ABI 与生成 helper 的契约 |
| sockets | Winsock：`WSAStartup`/`WSACleanup`/`WSAGetLastError`/`closesocket`/`SOCKET` 64-bit、WSA 错误码 | POSIX `socket/bind/listen/accept/connect/getsockname/close/send/recv/sendto/recvfrom/setsockopt/inet_pton/getaddrinfo/freeaddrinfo`；句柄是 `int` fd（宽度/无效值 -1 相同但语义/错误 errno 不同）；无启动/清理；`socklen_t` 宽度与 `sockaddr_in`/`addrinfo` 偏移不同（BSD/macOS 的 `ai_addr` 偏移不能复用 +32）；错误码要映射到同一公开错误值或改成平台中立错误枚举 |
| 同步 | 生成的 SRWLOCK/CONDITION_VARIABLE helper + UCRT 堆 | 生成器或 sys 用 `pthread_mutex_t`/`pthread_cond_t`（或 futex/atomic 自旋+park），初始化/销毁/等待/唤醒语义与内存布局不同；`condvar_wait` 与互斥锁的绑定、虚假唤醒、超时（当前无超时）需分别定义；helper 生成层目前是 Win32 专属 |
| 线程 | 生成的 CreateThread/WaitForSingleObject/CloseHandle/GetSystemInfo | `pthread_create`/`pthread_join`、`sysconf(_SC_NPROCESSORS_ONLN)`（macOS 用 `sysctlbyname`）；入口 trampoline 的 `(int)->None` 和记录所有权需跨 ABI 重写；句柄类型/join 一次性语义要保留 |
| 文件 | 生成的 `RemoveDirectoryA`/`DeleteFileA`/`MoveFileExA`（ANSI 代码页） | `unlink`/`rmdir`/`rename`（或 `renameat2`/`renamex_np` 以保留“不覆盖目标”语义）；`fs.remove` 对文件/空目录的合并判断需重写；路径编码变成 UTF-8 字节，Windows ANSI 代码页限制消失但 macOS 归一化/NUL 规则不同 |
| ABI 细节 | x64 WinAPI 调用约定、C `int`=i32、64-bit 句柄、`str` 作为 C 字符串/字节指针 | SysV x64 / AArch64 调用约定、32-bit `int` 与 64-bit `size_t` 差异、`socklen_t`/`long`、错误号 errno 与 WSA 错误码不能混用；`extern c` 当前的 `int`/`i32` 映射需按平台验证 |
| 构建/链接 | 链接 UCRT/`ws2_32`（build 脚本/后端默认） | 链接 libc/pthread 等；`vela.pkg`/build 工具需目标平台库列表；本仓库目前无跨平台构建路径 |

因此本轮没有声称“跨平台”；`sys` 的目录/命名（`sys/windows.vel`）为将来新增
`sys/posix.vel` 留了位置，但选择机制、POSIX 实现、错误码映射和 ABI 验证都还没做。

## 8. 仍未解决 / 不在本轮范围

- **llvm_shim 的 LLVM-C FFI**：本轮 task-37 没有改 `compiler/**`，没有把 `vshim_*`
  迁入 `std.sys`；那是后续 `llvm-abi` 切片的工作：**第一切片已把 LLVM-C 声明
  typed 化并独立成 `llvm_sys` 包**（12 个 opaque 句柄类型、129 个私有 `unsafe
  extern c def`——旧文档 130/123 有误；llvm-abi 时 125，size 档新增 4 个——句柄/指针/字符串/out 参数全部 typed、
  129 个 typed 包装；7 个 `vela_*` 原始内存 helper 隔到 `vela_mem.vel`）。
  `llvm_shim` 仍是内部 int 句柄/状态块，经 `abi_bridge.vel` 桥接 typed 句柄；
  `llvm_backend` 不依赖 `llvm_sys`；`llvm_shim`/`llvm_backend` 0 个 raw extern。
  **未完成**：`llvm_shim` 内部 handle 全部 typed、所有权/生命周期类型化、删除
  `abi_bridge.vel` 与 int 桥（含 7 个 `vela_mem_*`、`std.sys` 的 int 指针 extern）、
  `usize`/`size_t`/`intptr_t` 平台宽度类型、32 位/跨平台 ABI（I-06/I-07 剩余）。
  `FFI_BOUNDARY.zh-CN.md` 已同步当前状态。
- **`run_command`/`shell`、`read_text`/`write_text`、`env`、`now`** 等是编译器/运行时
  builtin，不在 47 个 `extern c` 之列；仍未纳入 unsafe 能力边界（`ffi_boundary` 的既有
  缺口）。`std.fs.listing` 走 `io.shell` 即依赖此。
- **编译器/后端缺陷**：§6 的跨模块 struct/enum/Result 限制仍是当前阻塞；本轮的
  `from`-import、outcome struct 和 `*Handle` 命名是绕行方案，不应被当作最终语言设计。
  建议 arch-dev 在编译器后续修复后回归这些 workaround（可把 outcome 改回 enum、允许
  `sys.Socket` 拼写、或让 `Result[T, E]` 接受跨模块 struct payload）。
- **无模块能力隔离**：unsafe 仍是词法上下文，任何模块都能自己写 `unsafe extern c def`
  或调用 `std.sys.windows.win_*`（需要 unsafe 块）；`std` 的收口靠代码结构/审计与（若
  arch-dev 增加）checkrepo 文本规则，不由语言强制。本轮没有改 `tools/check-repository.vel`；
  验收时以计数命令确认业务模块为 0。
- **平台/语义未扩展**：IPv4 TCP/UDP、阻塞调用、首个 IPv4 DNS、单条 `SO_RCVTIMEO`/
  `SO_SNDTIMEO` 超时不变；IPv6、TLS、地址列表、connect 超时/取消、errno 风格的统一错误、
  Windows ANSI 路径到 Unicode API 的迁移、长路径/设备命名空间、目录枚举的 Web 化等均未做。
- **FFI 类型表达力**：没有 struct by value、回调函数指针类型、变参、packed/对齐属性、
  显式 link library 声明；`sys/windows.vel` 的 `getaddrinfo` 以 `service: int` 传 0 表示
  NULL 指针，`send` 的 `buf` 用 `str` 表示 C 字节指针——这些是现有 ABI 约定的实际写法，
  仍需后续 FFI 类型系统支持才更安全。
- **错误/所有权检测**：没有 handle 已关闭标志、重复关闭检测、`Mutex`/`Condvar` 配对检查、
  `StartupHandle` 使用次数检查、`channel` 释放后检测；这些都在 §4.4 声明为调用者契约。
- `std.mem`/`std.bytes` 的 raw-address API 现在是 `unsafe def`，安全代码不能调用；
  unsafe 内仍允许越界/悬垂/双重释放且无 provenance/边界检查，typed pointer 也仍无
  provenance 与边界检查；不是“内存安全”的声称。

## 9. 验证与证据

本轮工作树基线 `main` 592cf6a，分支 `team/ffi-sys`；没有改 `compiler/**`、`tools/**`、
`docs/FFI_BOUNDARY.zh-CN.md`（因此 fixpoint 输入未变）。在 `vela-team-ffi` worktree 执行：

```powershell
# 全量 460 用例（含 selfhost fixpoint）
.\tests\run.ps1 -Quiet
# 期望：460 passed, 0 failed (868 captures)；fixpoint 51,229,561 bytes 一致

# 验收计数（迁移后应为 sys/windows.vel: 47，其余模块 0）
Get-ChildItem library/std/src -Recurse -Filter *.vel |
  Select-String -Pattern '^\s*unsafe extern c def ' |
  Group-Object Path | ForEach-Object { "$($_.Name): $($_.Count)" }

# checkrepo（build/ 下工具；输出首行 tracked files + RESULT: ok）
.\tools\check-repository.ps1
```

实际结果（本分支提交前/后在 worktree 内复现）：
- 全量：**460 passed, 0 failed（868 captures）**；`selfhost_fixpoint` 通过，fixpoint IR
  两代一致（**51,229,561** 字节；`build/fixpoint-bootstrap.ll` = `build/fixpoint-stage2.ll`）。
- 定向：`-Filter net` 5/5（11 captures）、`-Filter sync` 15/15（30 captures，含 3 个
  native sync 测试 + async/refuse 过滤项）、`-Filter thread_library` 1/1、`-Filter fs_library`
  1/1；`examples/thread.vel` 与 `examples/fs.vel` 均为 compiled。
- checkrepo（`tools/check-repository.vel` 构建出的 `tools/check-repository.exe -MaxMB 5`，
  在本次 3 个新文件已 `git add` 后执行）：`check-repository: 1042 tracked files, limit 5 MB,
  no generated or non-language artifacts` + `RESULT: ok`。
- 外部入口计数：`sys/windows.vel` 47，其它所有 `library/std/src/**` 0；业务模块无
  `unsafe` 代码块。`sys/windows.vel` 的 47 个声明名称与 `docs/FFI_BOUNDARY.zh-CN.md`
  迁移前的 47 个名称一一对应（mem 15 = 7+8，net 18，sync 9，thread 3，fs 2）。
- 编译器源未改；`build/fixpoint-bootstrap.ll` 与 `build/fixpoint-stage2.ll` 均为
  51,229,561 字节（由构建流程产生，未提交）。

### 复现说明

- 构建/测试只在 `vela-team-ffi` worktree 内做；`build/`、`tests/.work/` 为生成物不提交。
- `git status --short` 预期只有：`library/std/src/sys/{mod,windows}.vel`（新增）、
  `library/std/src/{net,mem,sync,thread,fs}/mod.vel`、`tests/cases/core/{7 个 net/sync
  测试}`、`examples/thread.vel`、本文件。
- 测试与示例输出/golden 未因句柄类型迁移改变；需要迁移的仅是句柄的类型标注/初始化
  sentinel 与 `Array[thread.Thread, N]`。

## 10. 相关文档

- [FFI_BOUNDARY.zh-CN.md](FFI_BOUNDARY.zh-CN.md)：`unsafe` 语法/检查器、任务 13 边界；
  已按 main `6590f11` 同步：std 的 47 个 OS/C extern 已收口到 `sys/windows.vel`，
  业务模块 0 extern；safety-api 后业务模块可在受限入口内出现 `unsafe`（裸地址/
  可伪造句柄/误用 free 入口改为 `unsafe def` 或私有字段拒绝，`Buffer` move-only、
  `Channel` 不透明 typed handle）；`std.sys` 仍是 std 模块、Windows-only；编译器
  侧为独立 `llvm_sys` 包（12 个 opaque 句柄类型 + 129 个私有 LLVM-C extern 全部
  typed 指针 + 129 个 typed 包装）+ `llvm_shim` 的 int 句柄桥 `abi_bridge.vel` +
  `vela_mem.vel` 的 7 个 `vela_*` raw-memory helper + driver 私有 `_exit`；
  I-06/I-07 剩余项已列；task-25（in_progress，第一、第二切片已落）/38/39（第一
  切片已落，其余开放）/40（已完成）/19（构建/测试缓存、size 档与脚本源码减半
  已落，未达 100×；脚本源码减半非代码量减半）指向已列。
- [PACKAGES.zh-CN.md](PACKAGES.zh-CN.md)：`std.*` 查找规则、`library/std/src` 布局；
  已按 main `6590f11` 同步编译器 9 包 workspace 与 std 收口状态，并修正包构建对
  LLVM shim 目标的旧说明。
- [MEMORY_MODEL.zh-CN.md](MEMORY_MODEL.zh-CN.md)：typed raw pointer、`std.mem` raw API、
  `unsafe` 原语与 §7 缺口（本文件 §4.5 的边界定义沿用）。
- [CONCURRENCY_MODEL.zh-CN.md](CONCURRENCY_MODEL.zh-CN.md)：mutex/condvar/channel/thread
  的契约；typed handle/word codec 不改变其并发语义。
- [STD_AUDIT.zh-CN.md](STD_AUDIT.zh-CN.md)、[LANGUAGE_AUDIT.zh-CN.md](LANGUAGE_AUDIT.zh-CN.md)、
  [FEATURE_GAP_MATRIX.zh-CN.md](FEATURE_GAP_MATRIX.zh-CN.md)：FFI/系统层成熟度与缺口的
  上位记录；本文件只补 task-37 的 sys/PAL 切片，不把其声明的未成熟项写成已完成。

## 11. safety-api 第一切片验证（branch `team/safety-api`，基于 main `cb7bb13`）

工作树：`C:\Users\Administrator\Downloads\vela-team-safety`；行尾/编码按仓库
`.gitattributes`（`* -text`）原样保留。

- **全量**：`build\build.exe -TestOnly -Shards 6 -Quiet` → **517 passed, 0 failed
  （517 checks, 935 captures）**；`selfhost_fixpoint` 通过（两代 LLVM IR 逐字节
  一致）。基线 487 checks + 本切片新增 30（28 refuse + `sync_typed_channel` +
  `mem_typed_alloc_safe`）= 517。编译器源未改，seed 未重打。
- **定向**（`build\build.exe -TestOnly -Fast -Filter ...`）：`sync_` 27/0、
  `net_` 6/0、`bytes_` 5/0、`mem_` 11/0、`ptr_` 26/0、`unsafe` 10/0、
  `_safe_refuse` 28/0、`thread` 2/0、`builder_demo` 1/0、
  `std_private_ctor` 1/0。
- **新增正例**：`tests/cases/core/sync_typed_channel.vel`（native；golden
  `tests/golden/sync_typed_channel.out`）覆盖 typed `Channel` 经 unsafe codec
  跨线程（41→42）、invalid channel 的全部安全操作、锁/条件变量 codec 往返与
  lock/unlock/wake/free；`tests/cases/core/mem_typed_alloc_safe.vel`（`ok`）固定
  typed alloc/null 仍可从安全函数使用。
- **新增 refuse（28 个，`tests/manifest.txt` + `tests/golden/*.err`）**：
  `mem_block_safe_refuse`、`mem_load_i64_safe_refuse`、`mem_store_i64_safe_refuse`、
  `mem_load_byte_safe_refuse`、`mem_store_byte_safe_refuse`、`mem_copy_safe_refuse`、
  `mem_fill_safe_refuse`、`mem_release_safe_refuse`（8 个裸地址入口）、
  `mem_sys_raw_safe_refuse`（std.sys 绕过）、`bytes_text_at_safe_refuse`、
  `bytes_append_safe_refuse`、`bytes_buffer_copy_refuse`（Buffer 复制/moved value）、
  `sync_mutex_to_word_safe_refuse`、`sync_mutex_from_word_safe_refuse`、
  `sync_condvar_to_word_safe_refuse`、`sync_condvar_from_word_safe_refuse`、
  `sync_channel_to_word_safe_refuse`、`sync_channel_from_word_safe_refuse`、
  `sync_channel_free_safe_refuse`、`sync_mutex_free_safe_refuse`、
  `sync_condvar_free_safe_refuse`、`sync_mutex_unlock_safe_refuse`、
  `sync_condvar_wait_safe_refuse`、`sync_channel_int_arg_refuse`（旧 int 句柄实参
  类型错）、`sync_channel_forge_refuse`（私有 Channel 构造拒绝）、
  `net_shutdown_safe_refuse`、`thread_join_safe_refuse`、
  `sys_mutex_unlock_safe_refuse`（std.sys 绕过）。
- **迁移的既有用例/示例**（输出/既有 golden 未变）：`bytes_basic`、`bytes_buffer`、
  `sync_channel_close`、`sync_channel_mpmc`、`sync_condvar`、`net_dns_local`、
  `net_tcp_loopback`、`net_tcp_timeout`、`net_udp_loopback`、`examples/mem.vel`、
  `examples/thread.vel`；`std_private_ctor` 因 `Buffer` 新增私有 token 字段而把
  构造参数数从 3 改为 4（诊断文本/golden 不变）。
- **checkrepo**：`tools\check-repository.ps1` 输出 `RESULT: ok`（tracked files 数
  随本切片新增的 59 个文件增加；以提交前实际输出为准）。

**仍安全可触达的 UB 审计（本切片范围）**：`std.mem`/`std.sys.mem_*`/`std.bytes`
裸地址、`std.sync` 伪造 channel/lock codec、invalid channel、free/unlock/wait/join
的误用均已改成 `unsafe def` 或类型/私有字段拒绝；审计未发现仍可从安全代码直接
触达的裸地址解引用、可伪造句柄消费或释放 API 的 UB。**unsafe 内部仍无运行期
检查**（越界、悬垂、double free、数据竞争、错配的 mutex/condvar 仍是调用者合同）。
剩余缺口：RAII/Drop（`Mutex`/`Condvar`/`Channel`/`Thread` 仍 Copy、free/join 不消费
句柄）、`Send`/`Sync`、泛型 `Sender[T]`/`Receiver[T]`、typed thread spawn、
`Mutex<T>`+guard/poisoning、M:N 调度——全部仍是 **task-38** 未完成项；完整
内存/安全引用模型（`&T`/`&mut T`、生命周期、provenance、typed free、切片）仍是
**task-25**；`bytes.Buffer` 有 token 防别名但仍无自动 Drop。

### 当前门禁（main `6590f11`，safe-refs 第二切片 + 缓存 + size 档 + 脚本源码减半）

- 全量 **570 passed / 0 failed**（570 checks，1,010 captures，含 `selfhost_fixpoint`；
  引用用例 11 run + 42 refuse）；
  fixpoint **54,736,467 bytes identical**（比较两代默认 O2 IR）；`checkrepo` ok
  （**1,281 tracked files**）；
  seed **1,767,303 字节**（SHA-256
  `DE0CFCD8C6CCA5795E78EEC64481C617B48C74407267211E2D5F3FD21D217D4D`），解压
  `build/vela.exe` **4,976,128 字节**（SHA-256
  `D2DDA0D37EBD3BACDAA2E45DDFD20D692F87B934FE41CDEC17DB76A2627E57E5`）。
  历史：基线 517 checks + safe-refs 第一切片新增 29（5 run + 24 refuse）= 546；
  safe-refs 第二切片后为 570（11 run + 42 refuse，1,010 captures）。**safety-api
  之后的当前边界**见本文件顶部“状态更新（main 6590f11）”与 `FFI_BOUNDARY.zh-CN.md`
  当前状态节。size 档（默认 `oz`）**二进制未达减半**（compiler 8,412,672→
  4,976,128 B −40.85%、seed 2,719,827→1,767,303 B −35.03%、vela-pkg.exe
  345,600 B，稳态完整构建约 428s）；内容哈希构建/测试缓存（仅 Vela，`f777fa3`）
  热实测（`team/scripts-core` 分支）`build\build.exe -Quiet` 0.78–1.1s、热全量
  测试 1.0s，经未改 PowerShell stage0 `tools\build.ps1 -Quiet` 热全量 3.3s
  （未达 100×/2.5s）；**脚本源码已减半**（`88165cd`/`6590f11`：四项 5,636 行/
  203,676 B → 2,717 行/99,734 B，48.2% 行/49.0% 字节；非代码量减半：纯代码行
  4,744→2,698 −43.1%，注释 572→19、空行 320→0、2 空格缩进）。
- **安全引用第一、第二切片（`c79dbc7`/`de21926`）**：`&T`/`&mut T`、`&place`/
  `&mut place`、`*r` 读/写、函数参数引用、保守词法借用检查、`&T` Copy/`&mut T`
  move-only、解释器 `interp_ref.vel` + LLVM 双路径一致、返回引用+单输入生命周期
  省略、`&*r`/`&mut *r` 重借用、`*r += v`、通过引用调方法；11 run + 42 refuse
  （`ref_*`）。仍缺 NLL/显式生命周期参数（`'a`）、多输入引用消歧、引用字段/
  struct/enum/数组/闭包/全局聚合、方法返回引用、引用与 raw pointer/FFI 转换、
  Send/Sync/async 引用、Drop/部分移动、provenance/边界/UB 检测、数组/`str`/
  `bytes` 切片视图（只有 `str` 的 `s[a:b]`/`s[a:]`）；借用是根绑定粒度
  （`&mut s.a` 与 `&s.b` 冲突）。安全引用仍保守，**不可宣称比 Rust 安全**。
  **task-25 仍 in_progress/未完成**；FFI 侧 `llvm_sys` typed ABI 已落第一切片
  （当前 129 个 LLVM-C extern），但 `llvm_shim` 内部 int 句柄/状态块、
  `abi_bridge.vel`、7 个 `vela_mem_*` int 地址与 `std.sys` 47 个 extern 仍是
  x64 int 指针 ABI（I-06/I-07 完整项未完成）。不得声称内存安全、比 Rust 安全
  或 FFI 成熟。
