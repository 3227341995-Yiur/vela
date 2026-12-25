# Vela 文本、格式化与类型化内存流（task-14 切片）

状态：本文件记录 `team/strings`（基于 main `10a0ddb`）实际落地的标准库增量，
并明确哪些“建议目标”没有落地以及原因。这里描述的是实现切片，不是完整
`String`/`Reader`/`Writer` 生态的完成声明。

## 1. 落地清单

| 模块 | 新增/替换的真实能力 |
|---|---|
| `std.str` | 受检字节切片 `slice(s, start, end) -> Option[str]`；惰性 `Split`/`Lines` 迭代器替换固定 64 槽的 `split`/`lines`；`Parts` trait 与泛型 `join[P: Parts]` 替换固定数组 `join`/`join_lines`；保留并重写 `line_at` 到新 `Lines` 上 |
| `std.text`（新） | 严格 UTF-8 文本层：`char_count`、`chars`/`CharSeq` 标量迭代、`char_at`、`slice_bytes`、`slice_chars`、`split`、`lines`、`is_valid`、`TextError`/`error_text`、泛型转发 `join[P: Parts]` |
| `std.fmt`（新） | `Display` trait（`int`/`str`/`bool` 实现，用户类型可 `impl Display`）；泛型 `show[T: Display]`、`format[T: Display]`；`FormatSpec`（宽度、对齐代码、填充）；`format_fixed(value, precision, spec)`；`FormatError`/`error_text` |
| `std.io` | `Reader`/`Writer` trait（`mut self` 接收者，返回 `ReadOutcome`/`Result[int, IoError]`）；零拷贝 `StrReader`/`str_reader`；`StdoutWriter`、`StderrWriter`、`CountingWriter`；泛型 `read_all[R: Reader]`、`copy[R: Reader, W: Writer]`、`write_all_to[W: Writer]`；`try_write_file`、`lines(path)`、`count_lines`、`write_joined[P: Parts]`；删除固定 64 槽的 `read_lines`/`write_lines` |
| `std.fs` | `names_of` 迁移到惰性 `str.lines`，保持最多写 64 个名字到调用者数组的既有接口 |
| 示例/文档 | `examples/str.vel` 迁移并重新纳入 manifest（`str_library`）；`examples/io.vel` 改用 `io.lines`/`io.write_joined`；更新 `tests/golden/io_module.out`；审计表更新 |

## 2. `std.str`：字节层与无固定上限的 split/join

- `slice(s, start, end)` 只接受 `0 <= start <= end <= len(s)`，否则
  `Option.None`；返回借用切片（不复制字节）。它不做 UTF-8 校验——那是
  `std.text` 的职责。
- `split(s, sep) -> Split`：字段私有的惰性迭代器，`next()` 返回两变体
  `SplitStep`（`SplitDone`/`SplitValue(part: str)`），可直接 `for part in ...`。
  非空分隔符按出现位置产出所有片段，包括连续分隔符产生的空片段和结尾分隔符
  之后的最后一段；不存在的分隔符产出一整段。空分隔符保留旧字节规则：非空源
  产出整串作为一段，空源产出零段；`std.text.split` 对空分隔符返回类型错误
  `EmptySeparator`。没有 64 段上限，也不会丢弃调用者未预留的部分。
- `lines(s) -> Lines`：惰性行迭代器（两变体 `LineStep`）。按 `\n` 分行，
  仅对紧跟 `\n` 的单个 `\r` 做 CRLF 去除；末尾换行不产生额外空行；空串为
  零行；`"\n"` 是一行空串；末尾孤立的 `\r` 保留。`line_at(s, i)` 在新迭代器
  上实现，越界或空串返回 `""`。
- `Parts` trait：`def next_part(mut self: Self) -> Option[str]`。`Split`、
  `Lines`、`text.CharSeq` 和测试中的用户类型都实现它。
- `join[P: Parts](mut parts: P, glued: str) -> str`：用 48 层局部数组做
  **二进制计数器**累加片段（每层保存一个 2^k 规模、已按顺序拼接的块）。
  到达的片段带着 `glued` 前缀（首段除外）并入最低空闲层，占用时与同层旧块
  合并进位，最后从最高层到最低层顺序拼接。这样每个字节被复制 O(log k) 次
  （不是 O(k) 次前缀复制）；超过 2^48 段后顶层继续追加，正确性不变但平衡
  退化。48 层是平衡深度上限，不是片段数上限。`Split.join(glued)`/
  `Lines.join(glued)` 是等价的方便方法。
- 迁移：删除旧签名 `split(s, sep, mut out: Array[str,64])`、
  `lines(s, mut out)`、`join(parts, n, sep)`、`join_lines(parts, n)`。
  `io`/`fs` 与示例同步迁移，完整套件验证。

## 3. `std.text`：严格 UTF-8，不猜测、不替换

- 校验复用 `std.encoding` 的严格标量解码规则（`Utf8Decoder`）：过长编码、
  UTF-16 代理、超过 U+10FFFF、截断序列、坏续字节与孤立续字节都被拒绝，原因
  字符串带字节偏移，与 `utf8_validate` 同义。
- `TextError` 变体（模块内唯一）：`InvalidUtf8(reason)`、`OutOfRange(index)`、
  `NotBoundary(index)`、`Range(start, end)`、`EmptySeparator`；`error_text(e)`
  给出可读句子。
- `char_count(s) -> Result[int, TextError]`：校验并计数 Unicode 标量。
  `is_valid(s) -> bool` 是布尔快捷方式。
- `chars(s) -> Result[CharSeq, TextError]`：先验证**整个**输入，成功后返回
  标量迭代器；每个标量是源串的借用子串（一个完整 UTF-8 序列，可为 NUL），
  `for c in seq` 直接使用。出错时不会先产出合法前缀再失败——测试
  `chars_bad_tail` 固定“合法前缀 + 尾部非法字节”整体报错。
- `char_at(s, index) -> Result[str, TextError]`：按 Unicode 标量下标取标量
  子串；越界为 `OutOfRange`；非法输入先报 `InvalidUtf8`。
- `slice_bytes(s, start, end) -> Result[str, TextError]`：先验证整串；范围
  非法为 `Range(start, end)`；端点落在多字节标量内部为 `NotBoundary(byte_index)`；
  合法时返回借用切片，允许 `start == end`（含 0 与 len）的空切片。
- `slice_chars(s, start, end) -> Result[str, TextError]`：按标量下标开区间
  切片，边界处按字节偏移取子串；范围为 `0 <= start <= end <= char_count(s)`，
  否则 `Range(start, end)`；整串先验证。与 `slice_bytes` 不同，标量下标切片
  不会产生半个标量。
- `lines(s)`：先验证，再返回 `str.Lines`（同样的 CRLF/尾换行规则）。
- `split(s, sep)`：非空分隔符；`s` 与 `sep` 都必须为合法 UTF-8，否则
  `InvalidUtf8`；空分隔符为 `EmptySeparator`。返回惰性 `str.Split`，片段为
  源串借用切片，无数量上限。
- `join[P: Parts](mut parts: P, glued: str) -> str`：转发到 `str.join`，用于
  `text.join[text.CharSeq](seq, "-")` 或用户 `Parts` 实现。
- 未做：字素簇（grapheme）、Unicode 规范化、大小写折叠、区域排序、East
  Asian 显示宽度、无效输入的 lossy 替换模式。这里只处理 Unicode 标量。

## 4. `std.fmt`：Display 协议与显式格式规格

- `trait Display { def display(self: Self) -> str }`；模块内实现：`int`
  （`str.int_text`）、`str`（自身）、`bool`（`"True"`/`"False"`，与 `print`
  一致）。其它类型（包括测试里的用户 `Point`）在自己的模块 `impl Display`
  后即可用于：
  - `show[T: Display](value: T) -> str`；
  - `format[T: Display](value: T, spec: FormatSpec) -> Result[str, FormatError]`。
- 未给 `float` 默认 `Display`：本语言的浮点文本需要显式小数位且当前
  `to_str_f` 截断而非四舍五入，隐藏一个“默认精度”会掩盖语义。改用
  `format_fixed(value: float, precision: int, spec: FormatSpec)`，底层调用
  `str.to_str_f` 再走同一校验/对齐；负精度报 `NegativePrecision`。
- `FormatSpec { pub width: int, pub align: int, pub fill: str }` 与构造函数
  `spec(width, align, fill)`。对齐代码为 `left()`、`right()`、`center()`
  （0/1/2）；结构体字段不能放 enum 的基础设施限制下用 int + 运行时校验表达，
  非法代码报 `InvalidAlign`。`center` 在缺失宽度为奇数时把多出的一个填充放
  右侧；宽度为负报 `NegativeWidth`。
- 宽度用 `text.char_count` 计算 **Unicode 标量个数**，不是字节数（测试用
  é、· 等多字节标量）；也不是终端列宽/字素宽度。`fill` 必须恰好是一个
  合法 UTF-8 标量（空、多标量、非法 UTF-8 均为 `InvalidFill`）；渲染值为
  非法 UTF-8 时为 `InvalidText(reason)`。`FormatError` 变体为
  `NegativeWidth`/`NegativePrecision`/`InvalidAlign`/`InvalidFill`/`InvalidText`，
  `error_text` 输出说明。
- 未做：printf 风格模式串解析、f-string `{...}` 改走 `Display`（编译器仍用
  既有内建插值）、千位分隔/科学计数/本地化、浮点舍入与最短往返。

## 5. `std.io`：类型化内存流与真实 Writer

- 旧文件 API `read_file`/`write_file`/`append_file`/`is_present` 的运行时限制
  仍是事实：缺失文件与空文件都读成 `""`，写只能回答 bool。新增
  `try_write_file(path, body) -> Result[int, IoError]` 只对写失败给出类型化
  `IoWriteFailed(path)`，**故意没有** `try_read_file`，因为现有运行时无法
  区分“缺失”和“空”，不制造假 Result。
- `Reader`：`def read(mut self: Self, max_bytes: int) -> ReadOutcome`；
  `ReadOutcome` 为 `ChunkData(text)`（非空字节块）、`StreamEnd` 或
  `ReadError(reason)`。`StrReader`（`str_reader(data)`）以偏移只读切片实现
  零拷贝内存读；`position()/remaining()` 可查询；`max_bytes <= 0` 返回
  `ReadError("read size must be positive")`，不移动游标。
- `Writer`：`def write_all(mut self: Self, text: str) -> Result[int, IoError]`，
  约定写满全部字节或返回 `Err`。`StdoutWriter` 通过 `emit_str` 原样写出；
  `StderrWriter` 通过 `warn_str` 写标准错误；`CountingWriter` 只计数（用于
  验证状态经 `mut self` 推进）。三者字段私有，状态通过 `bytes_written()`/
  `count()` 读取。
- 泛型函数（显式类型实参）：
  - `read_all[R: Reader](mut r: R) -> Result[str, IoError]`：每次读 4096 字节，
    用与 `str.join` 相同的 48 层二进制计数器拼接块（无分隔符），Reader 失败
    映射为 `IoReadFailed(reason)`。测试覆盖空输入、含 NUL/高位字节、5000
    字节跨块以及 70 个块的多层合并。
  - `copy[R: Reader, W: Writer](mut r: R, mut w: W) -> Result[int, IoError]`：
    把每个块写入 Writer，返回总字节数；用 `?` 原样传播 Writer 的 `IoError`；
    Writer 返回 `Ok(n)` 且 `n != len(chunk)` 视为违约，报
    `IoWriteFailed("writer reported a short write")`；Reader 失败映射为
    `IoReadFailed`。
  - `write_all_to[W: Writer](mut w: W, text: str)`：调用任意 Writer 的便捷
    泛型包装。
- 文件行读取：`io.lines(path) -> str.Lines`（整文件读入后的惰性行迭代器）、
  `count_lines(path)` 基于它；`io.write_joined[P: Parts](path, parts, sep)`
  用泛型 `str.join` 生成文本后整文件写入。删除 `read_lines`/`write_lines`
  的固定 64 槽接口。`examples/io.vel` 已迁移；`count_lines` 对
  `"alpha\nbeta\n"` 现在如实回答 2（旧实现在尾换行后多算一个空行给 3），
  golden 已更新并在解释器/编译两条路径核对。
- 未做：可增长的内存 Writer（没有解释器可用的拥有型可变字符串缓冲）、
  文件句柄/流式读写、目录元数据/存在性/错误码、异步流、编码转换流。
  `bytes.Buffer` 仍是仅编译路径的 raw-memory 工具。

## 6. 所有权、可见性与引擎一致性

- 全部新逻辑是纯 Vela + 既有 builtin/运行时边界，未增加 C 导出或编译器
  语义；因此不需要改 bootstrap，也不需要新增 VM 对象。
- 所有新模块内部辅助函数保持私有（如 `text.validated_count`、
  `fmt.apply_padding`、`io.StrReader` 的读取实现）；`std_private_text` 拒绝
  用例固定私有函数不可跨模块访问；`fmt_refuse_no_display` 固定缺失
  `Display` 约束是类型错误（诊断）而不是运行时失败。
- `str.Split`/`Lines`、`text.CharSeq`、`io.StrReader` 等都是有状态 struct，
  字段私有；值语义复制迭代器不会影响外部原绑定（`for` 沿用协议复制语义）。
  缓冲区借用切片（`substr`）指向不可变 `str` 的持久/字面量存储，生命周期
  跟随源串，不需要额外所有权标注。
- 已确认两条执行路径一致：新增 `run` 用例 `text_basic`、`fmt_basic`、
  `str_stream`、`io_stream`、`str_library` 均由解释器与编译程序各跑一次并
  逐字节比较 stdout；`io_stream` 的真实 stderr 输出在两条路径上也一致
  （由测试运行器单独捕获，不进入 golden 的 stdout）。两个拒绝用例只走
  `check` 并比对完整诊断 golden。

## 7. 仍缺的能力（不要误读为已成熟）

1. **拥有型可增长 UTF-8 String/builder 没有落地**：当前所有 struct/enum
   都是 Copy 值类型，数组是唯一非 Copy 堆句柄且不能作为 struct 字段或函数
   返回值；解释器没有裸内存原语。没有语言级 `String`/move/Drop/动态字段，
   就不可能在解释器和编译路径同时提供真正拥有、可增长、可释放的文本缓冲。
   `bytes.Buffer` 继续只是原生编译路径的显式释放字节缓冲；本轮没有用固定
   槽数组或仅编译实现冒充完整 String。
2. split/lines 已无固定槽限制、join 已无固定片段数限制，但 `join` 仍受
   48 层平衡深度约束（超过 2^48 段正确但退化为左侧累积）；没有 rope/分段
   链表或流式输出到 Writer 的通用 `join`。
3. `std.text` 只按 Unicode 标量工作；没有字素、规范化、大小写折叠或显示
   列宽；没有 lossy 解码模式。
4. `std.fmt` 没有接入 `f"..."` 编译器插值，没有 float 默认 Display，没有
   完整 printf 模式或本地化。
5. `std.io` 的类型化文件流需要运行时提供文件句柄/元数据/错误码；目前只有
   内存 Reader、stdout/stderr/计数 Writer 和整文件 `try_write_file`。
   `bytes.Buffer` 尚不能作为 Writer 后端（仅编译路径且无解释器实现）。

## 8. 测试与验证

新增用例（manifest 尾部 task-14 组）：

- `tests/cases/core/text_basic.vel`（run）：标量计数/迭代边界（1–4 字节、
  NUL、空串、U+10FFFF）、严格错误矩阵（过长 2/3/4 字节、代理、超范围、
  截断、孤立续字节、坏续字节、合法前缀+尾部非法）、`slice_bytes`/
  `slice_chars`/`char_at` 边界与错误优先级、`split` 多字节分隔符与 150 段、
  `join` 转发与 `?`、`TextError` 文本。
- `tests/cases/core/fmt_basic.vel`（run）：int/str/bool Display、用户类型
  `impl Display`、left/right/center 偶/奇填充、宽度按标量而非字节（é、·）、
  多字节单标量填充、`format_fixed`、全部 `FormatError` 变体与消息。
- `tests/cases/core/str_stream.vel`（run）：`slice` 的 Some/None 边界、
  Split 各种形态与空分隔符规则、Lines CRLF/尾换行/空/孤立 CR、`line_at`、
  1..70 段的 `join` 平衡验证、150 段、空 `Lines` join、用户 `Parts` 实现。
- `tests/cases/core/io_stream.vel`（run）：StrReader 分块、非法读取大小、
  EOF、任意字节、5000 字节跨块 `read_all`、70 块 TickReader、`copy` 到
  Counting/Stdout/Stderr Writer、Reader/Writer 失败与 short write、空写、
  `try_write_file` 成功/空文件/目录失败、`io.lines` CRLF、缺失文件行数、
  `IoError.error_text`、`write_once`。
- `str_library`（`examples/str.vel`，run）、`io_module`（`examples/io.vel`，
  run）迁移；`tests/golden/io_module.out` 更新为新的行计数语义。
- 拒绝用例：`fmt_refuse_no_display`（缺 `Display` 实现）、
  `std_private_text`（私有辅助不可访问）。

验证记录：见任务提交说明（完整 `tests\run.ps1` 结果与 fixpoint、受影响
filters）。
