# Owned text, growable collections and typed buffered file IO (task-21)

状态：**已在 `team/strings` 完成并验证的切片**。分支以 `c926cf3` WIP 为起点，先后合并了
main `ccd86b8`（显式 `unsafe` FFI 边界、typed raw pointer、AST 139264 与包 manifest）
与后续 main `bb4c471`（含 `4fcf168`：typed-pointer `vl$ptr_*` helper 改为 LLVM 后端
生成并移除 9 个 `vela_ptr_*` C 导出；以及 `b4fccab`/`d96bb27`：Windows 默认 arena
改为镜像 BSS 支撑）。保留 main 的 unsafe 门禁、typed raw pointer/生成的 helper 与
BSS 默认 arena，同时在同一次合并里保留 move-only `token` kind、runtime 句柄表、
owned 文本、Codec 约束泛型集合与缓冲文件 IO。原生 bootstrap seed 已按新基线重新生成。
这里记录的是本轮真实交付与明确限制，不是“标准库已成熟”的声明。

> 状态更新（main `6590f11`，2026-12-30；脚本源码减半）：本文是 task-21 当时切片记录；其中
> `runtime/vela_llvm_runtime.c` 的 C 运行时句柄表/文件实现与“C `fopen` ANSI”
> 描述已被后续 P0 完全自举收口取代——C/C++ 跟踪源 0、`runtime/` 删除、C 运行时
> 导出 0，当前对应语义由 LLVM 生成的 `vl$rt_*` helper 与 `std.sys`/`sys/windows.vel`
> 平台边界承担（task-37 后业务模块 0 extern；safety-api 后 `std.bytes` 裸访问为
> `unsafe def`、`Buffer` 为 move-only，业务模块可在受限入口内出现 `unsafe`）。
> 本切片的库 API/限制结论仍有效；完整内存/安全引用模型由 task-25 承担（in_progress，
> safe-refs 第一、第二切片 `c79dbc7`/`de21926` 已合入 `&T`/`&mut T`、保守词法借用
> 检查、返回引用+单输入生命周期省略、重借用、复合赋值、引用调方法，但仍远未
> 完整——无 NLL/显式 `'a`/引用字段聚合/切片/Drop/provenance，不可宣称比 Rust 安全）；
> `std.sync`/`std.thread` 重做由 task-38 承担（safety-api 已把 codec/free/
> unlock/wait/join 改为 `unsafe def`、`Channel` 改为不透明 typed handle，但无
> RAII/Drop/guard、`Mutex<T>`+poisoning、Send/Sync、泛型通道、typed thread spawn、
> M:N）；task-39 第一切片 `2581dd1` 已落地 encoding/str/path 线性化（8 KiB
> encoding 651.2 MB/385ms → 2.68 MB/17ms；新 100 KiB 42ms/8.5MB），runtime
> `ll_concat_into` malloc 不释放/arena 回收等仍开放；task-40 语言设计基线已完成
> （`7a21b21`：11 域 241 条机制、P0 42/P1 140/P2 59、19 个提案）；task-19 的
> `-Dev`/`VELA_NO_OPT`/`-Shards N`/`VELA_SIZE_OPT`/`VELA_NO_CACHE` 已加（6 shards
> 全量 570/0 冷约 136–181s；仅 Vela 的内容哈希构建/测试缓存 `f777fa3` 已合入——
> 热实测（`team/scripts-core` 分支）`build\build.exe -Quiet` 0.78–1.1s、热全量
> 测试 1.0s，经未改 PowerShell stage0 `tools\build.ps1 -Quiet` 热全量 3.3s，
> 未达 100×/2.5s；size 档 `01d8e3f` 二进制未达减半——compiler 4,976,128 B
> −40.85%、seed 1,767,303 B −35.03%、vela-pkg.exe 345,600 B，稳态完整构建约
> 428s；**脚本源码已减半**（`88165cd`/`6590f11`，四项 5,636 行/203,676 B →
> 2,717 行/99,734 B，48.2% 行/49.0% 字节；非代码量减半：纯代码行 4,744→2,698
> −43.1%，注释 572→19、空行 320→0、2 空格缩进）；无模块级增量编译/并行编译；
> 100× rustc 未测未达）。当前验证：570/0（1,010
> captures）、fixpoint 54,736,467、1,281 tracked files。task-25 完成前不得声称
> 内存安全、比 Rust 安全或生产成熟。

## 1. 编译器 / runtime 基元

- **move-only `token` kind（`K_TOKEN`=24）**：`token_new()` 产生一个零运行时数据的
  能力值。`ck_is_copy_packed` 将 `K_TOKEN` 与数组一样判为非 Copy；struct 含 token
  字段即自动非 Copy，普通赋值/传参移动后再次使用会被安全分析拒绝（拒绝用例
  `own_string_copy`）。kind 编号避开 main 的 `K_GROUP`=22、`K_PTR`=23。
- **三个双引擎 builtin**（ID 67–70，避开 main 的 cancel/group 52–56 与 pointer
  57–66；`token_new`=67、`rt_new`=68、`rt_int`=69、`rt_text`=70）：
  `rt_new(op,a,b,s)->int`、`rt_int(op,h,a,b,s)->int`、`rt_text(op,h,a,b,s)->str`。
  解释器与 LLVM 后端都按同一 ABI 调 runtime 导出
  `vela_llvm_rt_new` / `vela_llvm_rt_int` / `vela_llvm_rt_text`。
- **token 在 LLVM 后端的所有控件**：`ll_type_of`/`ll_type_of_st`（i64）、
  `ll_field_cells`（1 cell）、`ll_enum_put`（按 i64 写入）、`ll_enum_take`/
  `ll_enum_bind`（还原）以及 closure capture / async 参数 word 的 i64 分支。
  因此 `Result[String, TextError]`、`Result[TextBuilder,...]` 等含 token 字段的
  struct 可作为 enum payload 扁平化与绑定，两引擎一致。
- **runtime 句柄表**（`runtime/vela_llvm_runtime.c`）：一个 SRW 锁保护的动态槽表，
  handle=`((slot_index+1)<<32)|generation`；释放后槽位可复用但 generation 递增，
  旧/重复释放/0/-1 句柄都被查表拒绝，绝不按已释放地址访问。错误字为
  thread-local（async/thread 可重入调用）。
  - 字节缓冲：`malloc/realloc/free` 增长；操作含 append byte/text、get/set byte、
    truncate/clear/reserve/clone/release、slice/text copy、write-over。二进制安全
    （NUL/高位字节逐字节保留）。
  - 文件：`fopen` 读/写/追加，`fread`/`fwrite`/`fflush`/`fclose`；errno 映射为
    missing(1)/permission(2)/other(3)/invalid(4)/arg(5)/oom(6)。
  - `rt_int` clone 路径先快照源 data/len 再分配新槽：句柄表在满容量时 realloc
    不会留下悬挂 `slot` 指针。回归 `runtime_handle_growth` 分配满 64 槽后 clone
    强制表增长，两引擎通过。

## 2. `std.text`：owned growable UTF-8 文本

`String`（验证 UTF-8 不变量）与 `TextBuilder`（原始字节组装、finish 时整体验证）
都持有私有 runtime handle + 私有 `token` 字段；公开 API 不暴露 handle，克隆只能
显式调用 `clone()`。

- 构造：`string_new() -> Result[String, TextError]`、
  `string_with_capacity(cap)`、`string_from(s)`（严格验证后复制）、
  `text_builder()`、`text_builder_with_capacity(cap)`。
- `String`：`len()`（Unicode 标量数）、`byte_len()`、`capacity()`、`is_empty()`、
  `to_str()`/`to_str_copy()`（复制成持久 `str`；不暴露会因增长而悬挂的借用）、
  `push_str`（先验证）、`push_scalar`（必须恰为一个标量）、`push_ascii_byte`
  （0..127）、`clear`、`reserve`、`truncate_bytes`（拒绝切在标量中间）、
  `clone -> Result[String, TextError]`、`finish() -> str`（复制并释放）、
  `release() -> bool`。
- `TextBuilder`：`append_byte`（0..255，允许暂存半个标量）、`append_str`（原始
  字节）、`append_text`/`append_scalar`（先验证再追加）、`bytes_copy`（原始拷贝）、
  `truncate`、`clear`、`reserve`、`clone`、`finish -> Result[str, TextError]`
  （整体严格验证后释放，错误不泄漏 buffer）、`release`。
- `TextError` 增加 `AllocationFailed`，原有错误文本/变体不变。
- 资源：`finish`/`release` 为显式方法（见限制 1）；runtime 保证二次 finish/release
  返回失败而不是 double free。

## 3. `std.collections`：可增长泛型集合

`Codec` trait：`encode(self)->str`、`decode(self, data)->Self`、`same(self, other)->bool`。
内建实现：`int`、`bool`、`str`；用户 struct 可实现（测试 `Id`）。元素记录使用
20 位十进制长度前缀 + 20 位十进制偏移索引，存于 runtime 字节缓冲；因此容量无固定
槽/固定元素数上限，变长 `str` 与多字节内容可保存（decode 收到精确长度的 blob）。

- `List[T: Codec]`：`list_new(sample)`、`push -> Result[bool, CollectionError]`（新
  增）、`get(index) -> Option[T]`、`pop -> Option[T]`、`len`、`is_empty`、
  `clear() -> bool`、`clone -> Result[List[T], CollectionError]`、
  `release() -> bool`。增长由 runtime 缓冲 realloc 完成。
- `Map[K: Codec, V: Codec]`：`map_new(sample_k, sample_v)`、`put(key,value) ->
  Result[bool, CollectionError]`（`Ok(True)` 新键，`Ok(False)` 更新已有键）、
  `get -> Option[V]`、`contains_key`、`len`、`is_empty`、`clear`、`release`。
  线性扫描关联表（非哈希）；更新通过覆写 value 索引指向新追加值实现，旧 value
  字节留作垃圾直到 release；无 remove。
- 负例：`list_refuse_no_codec` 固定“类型实参未实现 `Codec` 约束”被拒绝。
- 注意：`List.clear`/`Map.clear` 返回 `bool`，不是 `Result`。原 `collections_grow`
  曾把 `li.clear()` 绑定到 `Result[bool, CollectionError]` 局部；checker 未拒绝此
  类型不匹配，LLVM 后端随后报 `loading an enum: a load needs a pointer to load
  from`。修正测试为 `bool` 后全部通过——这是**已观察到的 checker 缺口**，记录在
  限制中，不能宣称泛型方法返回类型检查已完备。

## 4. `std.io`：类型化缓冲文件 IO

- `IoError` 新增 `NotFound(path)`、`PermissionDenied(path)`；`error_text` 分别为
  `file not found: ...`、`permission denied: ...`；原有 `IoReadFailed`/
  `IoWriteFailed` 文本不变。
- `FileReader`：token-owned OS 文件句柄 + 8 KiB 预取缓冲。`open_reader(path) ->
  Result[FileReader, IoError]`；缺失为 `Err(NotFound)`，存在的空文件成功打开并读为
  `StreamEnd`。`Reader.read(mut self, max_bytes) -> ReadOutcome` 先服务缓冲，再从
  文件读至多 8 KiB；`max_bytes<=0` 返回 `ReadError("read size must be positive")`；
  `is_eof`；`close(mut self) -> bool`（双 close 安全返回 false）。
- `FileWriter`：token-owned 句柄 + `pending` 文本缓冲；`create_writer(path)`（截断）、
  `append_writer(path)`；`write_text` 小写入先挂起，`pending + text >= 8192` 时
  flush，大块直写；`pending_bytes`；`flush`/`close -> Result[bool, IoError]`；
  `Writer.write_all` 委托 `write_text`。短写与 flush/close 错误作为 `IoWriteFailed`
  返回；缓冲成功不代表已落盘，必须检查 close/flush 的 Result。
- 整文件结果 API：`try_read_file(path) -> Result[str, IoError]` /
  `read_entire_file`（缺失=NotFound，空文件=Ok("")），`write_entire_file(path,body)
  -> Result[int, IoError]`。旧 `read_file`/`write_file`/`lines`/`try_write_file` 因
  兼容保留并仍在文档中说明“缺失=空/仅 bool”的旧限制。
- 集成：`Reader`/`Writer` 泛型 `read_all`/`copy`/`write_all_to` 直接适用于
  `FileReader`/`FileWriter`（测试 `copy[FileReader, CountingWriter]`、
  `copy[StrReader, FileWriter]`、`write_all_to[FileWriter]`）。目录作为 read/write
  打开返回 `PermissionDenied("tests/.work")`（Windows 上 fopen 目录的映射）。

## 5. 测试与验证

新增用例（均在 `tests/manifest.txt`）：

- `owned_text`（run，解释器+编译逐字节一致，1,159 字节 stdout）：多字节/4 字节
  标量、NUL、TextBuilder 原始字节校验（过长/代理/超范围/截断/孤立续字节/合法前缀+
  坏尾）、非法 append 不改变长度、String 标量计数/字节数、cross-boundary
  truncate 拒绝、capacity 从 2/4 增长至 5000 字节、reserve/clear、clone 独立性、
  finish/release/二次 finish 安全。
- `io_file`（run，逐字节一致，1,051 字节 stdout）：缺失 vs 空文件、9009 字节
  缓冲写入跨 8 KiB 自动 flush、预取 4/100/8088/817 分块、EOF、read_all、两种
  generic copy、Writer trait 转发、append、目录权限错误、双 close 安全。
- `collections_grow`（run，逐字节一致，1,079 字节 stdout）：List[int] 300 元素
  增长/get/pop/clone/clear/release、List[str] 空串/多字节/长串、List[bool]、
  用户 `Id` Codec、Map[str,int] 更新/100+ 键增长/clear/release、Map[int,str]、
  Map[Id,int]、200 次 List 分配释放 churn、释放后操作失败安全。
- `runtime_handle_growth`（run，逐字节一致，143 字节 stdout）：64 个 live byte
  buffer 使句柄表满后 clone 强制表 realloc、clone 独立 append 不影响原 handle、
  释放/二次释放/长度失效、槽位复用 generation 不同、0/-1/stale handle 全部安全拒绝。
- 拒绝用例（`refuse`，精确诊断 golden）：`own_string_copy`（moved value 再用）、
  `std_private_owned`（私有 raw helper 不可跨模块）、`list_refuse_no_codec`
  （类型实参缺 `Codec` 约束）。

合并 main `bb4c471` 的 bootstrap 记录：阶段 A（seed=main `bb4c471`）LLVM IR
fixpoint **46,562,009 字节 identical**；随后提升阶段 A 为 interim seed、恢复完整
interpreter 分支并以 `tools/build.ps1 -RegenerateSeed` 生成最终 seed：fixpoint
**46,785,482 字节 identical**（bootstrap/stage2 两份 SHA-256 相同，前缀
`117A4F9ADFAF04D2`），最终 `compiler/bootstrap/vela-seed.exe.gz` **2,407,649 字节**。
此前合并 `ccd86b8` 时的 bootstrap（46,503,615 → 46,727,098、seed 2,405,557、runtime C
clone 修复后的 build C）已被这次新基线重建取代；clone 修复本身保留在 runtime C 中。
`tests/run.ps1 -UpdateDigests` 重录 digest 后运行最终完整套件：
**460 passed, 0 failed（460 checks，868 captures；含 `run_tests_accepted`、
`vm_accepted`、`selfhost_fixpoint` generation 2 IR 逐字节一致）**，以及 62 个
digest 锁重录后的 `run_tests_accepted`/`vm_accepted` 通过。
`tools/check-repository.ps1`：`RESULT: ok`（暂存后：`check-repository: 1017 tracked
files, limit 5 MB, no generated or non-language artifacts`）。

## 6. 真实限制（不可误读为成熟标准库）

1. **没有自动 Drop/析构**：所有 owned 资源（`String`/`TextBuilder`/`List`/`Map`/
   `FileReader`/`FileWriter`）必须显式 `finish`/`release`/`close`。方法接收者是
   借用而非线性消费（`finish(self: String)` 返回后原绑定仍在，可再调用；runtime
   拒绝失效 handle，但不会在作用域退出自动释放）。遗漏释放的绑定的内存/文件句柄
   活到进程结束。
2. **checker 泛型方法返回类型缺口**：`List.clear() -> bool` 被绑定到
   `Result[bool, CollectionError]` 局部时 `check` 通过，LLVM 后端才以“loading an
   enum”拒绝（本切片实际遇到，测试改为正确 `bool` 后通过）。泛型 struct 方法调用
   结果在赋值上下文的类型检查仍不完整，需后续修 checker（不在本轮范围）。
3. **解释器长循环后状态问题**：在 `81ef816` 基线上观察到在同一 interpreted main
   内循环调用返回 `Result` 的方法约 2000+ 次（阈值非单调，例如 2000 失败、3000
   通过、4000 失败、5000 失败）后，随后的结构体方法调用可能报
   `only a struct has methods`；compiled 路径正确。`owned_text` 的 5000 字节增长
   块已置于测试末尾以保持双引擎输出一致；合并 main `ccd86b8` / `bb4c471` 后尚未
   重新定位/修复此解释器堆/栈生命周期问题，是明确的鲁棒性风险。`collections_grow`
   的 300/200 次循环在合并后通过。
4. `Map` O(n) 线性扫描、无哈希、无 remove、无 tombstone；更新保留旧 value 垃圾。
   `List` 无 for-in 迭代器协议（泛型 Step enum 尚缺）；元素类型必须可按值传递且
   实现 `Codec`（非 Copy 元素不支持）。无 Set/Deque/Heap；`Codec` 无派生/通用
   序列化标准（编码由库与用户 impl 约定）。
5. 文件：无元数据/大小查询、seek、目录遍历、句柄删除、权限查询、原子替换、锁或
   async IO；Windows 路径仍走 C `fopen` 的 ANSI 字节约定（非 UTF-8 宽字符路径），
   错误只有文本 reason/path 无 OS 错误码；缓冲 Writer 成功不代表落盘。
6. 没有 `Display`→f-string 集成（f-string 仍由编译器内建格式化，不支持用户
   Display）；没有可增长内存 Writer（FileWriter 存在但未接 String 缓冲）；
   没有 grapheme/规范化/显示列宽；`bytes.Buffer` 仍是仅编译路径。
7. 低层 `token_new`/`rt_new`/`rt_int`/`rt_text` 是全局 builtin，stdlib 封装之外的
   程序可直接调用 raw int handle；这里依赖 runtime 对所有失效句柄安全拒绝，
   静态所有权只保护 `String`/`TextBuilder`/`List`/`Map`/文件包装的私有字段。
   token 本身不携带资源/析构信息，是向未来 Drop/线性句柄演进的静态占位。
