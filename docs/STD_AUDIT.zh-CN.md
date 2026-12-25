# Vela 标准库成熟度审计

状态：**审计与下一阶段清单，远未达成。** 这里按成熟通用语言的标准库要求检查当前
`library/std/src/`、编译器内建和运行时边界，不把演示程序或单个封装算作覆盖。

结论：当前标准库是原型级，不是成熟标准库。它的主要问题不是“少几个函数”，而是
错误模型会吞掉失败、没有泛型容器（固定 64 槽的 list/map 玩具已删除）、字符串只有字节原语、没有通用
迭代/格式化层；网络有 IPv4 TCP/UDP、主机名首个 IPv4 解析、纯 Vela IPv4 文本严格解析/格式化
和 socket 收发超时的阻塞起步，
编码有 UTF-8/UTF-16/UTF-32/percent/URL-safe Base64，新增严格 UTF-8 标量解码游标与
BOM 自动识别解码；`bytes` 新增仅编译路径可用的拥有型可增长 `Buffer`；时间有 UTC 公历转换与严格
YYYY-MM-DDTHH:MM:SSZ 子集；同步已有真实互斥锁、条件变量和有界 word 通道，
但线程安全类型、超时/取消、原子以及其余时区、哈希、压缩、进程和泛型容器仍缺失。

## 当前真实清单

`library/std/src/` 现有模块（按域归类）：

| 域 | 当前有什么 | 明确缺口 / 为什么还不成熟 |
|---|---|---|
| 字符串 | `str` 的字节索引、截取、查找、大小写 ASCII、split/join 固定 64 槽、格式化 int/float；`is_space`/`is_digit` 等内部辅助已私有 | 没有 Unicode 标量/字素处理、规范化、大小写折叠；不可变 `str` 的拼接可能反复复制；没有纯解释器可用的 builder/rope。`f"..."` 已支持任意表达式和 `{{`/`}}`，但还没有格式说明符，也没有把格式化统一委托给类型；`bytes.Buffer.append_text` 只是编译路径的字节/文本累积器 |
| 字节/编码 | `bytes`（借用 `mem` 区域与文本互转：`text_at`/`store_text`/`count`/`load_u8`/`store_u8`；`text_at` 改为平衡二分拼接，O(n log n) 字节复制；新增拥有型可增长 `Buffer`：`mem.block` 分配、最小 8 字节翻倍扩容、1 GiB 策略上限、`push`/`append_text`/`append_bytes`/`reserve`/`byte_at`/`set_byte`/`clear`/`truncate`/`text`/`finish`/`release`，越界和非法字节返回 False，`append_bytes` 拒绝与自身存储重叠，`finish`/`release` 释放存储）。`encoding`（hex、标准 Base64；UTF-8 严格校验/码点计数/单 Unicode scalar 编码；新增 `Utf8Decoder`/`ScalarResult` 标量游标与 `utf8_decoder`，和 `utf8_validate`/`utf8_codepoint_count` 共用 `scan_scalar`，拒绝过长编码/代理/超范围/截断/坏续字节并带字节位置，出错不前进；新增 `BomKind`/`bom_kind` 与 `UnicodeResult`/`decode_unicode`：按 UTF-8、UTF-16LE/BE、UTF-32LE/BE 的 BOM 去标记后严格解码（先判 4 字节 BOM 再判 2 字节），无 BOM 按 UTF-8，错误位置相对去 BOM 后的载荷；UTF-16LE/BE 显式端序编解码含代理对；UTF-32LE/BE 显式端序；percent-encoding 按 RFC 3986；URL-safe Base64 无 padding；失败返回 `Decoded`/`Invalid` 或 `UnicodeInvalid` 并带原因） | 仍只有字节与基础编码层；借用区域读写与 `Buffer` 只能编译运行（解释器无裸内存原语），且结构体按值复制会复制裸地址，目前是明确的单所有者约定，尚无 move/析构检查；没有跨块流式转码/增量 UTF-16/32 解码器、没有写 BOM 的编码器、没有 Unicode 规范化/大小写折叠/字素；没有 URL/CSV/TOML/YAML 应用编解码 |
| 容器/算法 | 固定 64 槽、int/str 专用的玩具 `list`/`map` 已删除；没有泛型容器；`bytes.Buffer` 是具体 u8 字节缓冲，不是泛型 Vec/List | 等泛型和所有权/迭代协议后再提供真正的 Vec/Map/Set/Deque/Heap；不拿固定槽数组或单元素类型的 Buffer 冒充泛型容器 |
| 错误处理 | 各域 API 自带带载荷的错误枚举（如 `DecodeResult`、`StartupResult`、`SocketResult`）配合穷尽 `match` 和 `errdefer` 语法；固定 `Ok(int)`/`Err(str)` 的玩具 `result` 模块已删除 | 没有通用 `Result<T,E>`、错误来源/链，不能统一表达 IO/网络/DNS 错误；`io` 仍用 bool 和空串报告失败。通用 Result 要等泛型，不再用固定 int/str 的假 Result 冒充 |
| 数学/数值 | `math`、int/float 基本运算、部分 `sqrt/pow` 等 | 没有随机数（更无 CSPRNG）、统计、矩阵、复数、大整数、常量集合；浮点转换和格式化语义不统一 |
| 时间 | `time` 的秒/毫秒、hms/mss；UTC 时间戳与 proleptic Gregorian 日历互转（days_from_civil/civil_from_days、weekday_from_days、闰年/月长）；严格 format_utc/parse_utc（YYYY-MM-DDTHH:MM:SSZ，0000–9999）返回域专用 UtcResult；内部补零/解析辅助 `two_digits`/`four_digits`/`parse_digits` 已私有 | 仅 UTC 与公历，无本地时区/DST、时区数据库、Instant/Duration 分离、单调时钟保证、亚秒/闰秒、宽松解析、本地化格式；`now_seconds` 仍过 float，精度/范围未成熟 |
| 路径 | 纯 Vela 的 `path`：basename/dirname/extension/stem/combine/is_absolute/is_relative/normalize/separator，均为词法操作；内部 `is_separator`/`without_trailing` 已私有；`normalize` 接受 `/` 与 `\\`、折叠空段/`.`，相对路径保留无法抵消的 `..`，drive、Unix root 与 UNC `\\\\server\\share` 根不越界 | 仍无 glob、大小写/长路径规则、链接解析；`combine` 暂不能叫 `join`，因为模块限定调用与 `str.join` 冲突时当前解析器不能区分 |
| 文件系统 | `io` 整文件读写、`fs` 删除/重命名/通过 shell + 临时文件列举 | 缺失文件与空文件都是空串；没有流式读写、追加原子性、元数据、目录遍历、权限、符号链接、原子替换；列举依赖子进程和 scratch 文件 |
| 进程/环境 | `io` 的 getenv/env_or/shell、内置 arg | 没有 argv 结构化封装、stdin/stdout/stderr 分离、捕获与管道、退出码/信号语义、超时、子进程生命周期 |
| I/O 与序列化 | 上述整文件/打印/行 split；只读单层字符串键对象的玩具 JSON 模块已删除 | 没有 Reader/Writer/trait/缓冲流；没有 JSON 解析/写回，等真实类型化解析器设计后再补，不为对齐名义保留假 JSON 模块 |
| 网络 | 新增纯 Vela `library/std/src/net/mod.vel`：IPv4 的阻塞 TCP 与 UDP（`startup`/`shutdown`；TCP listen/connect/accept/send_text/recv_text；UDP udp_bind/udp_send_to/udp_recv_from 带来源 IPv4/端口、支持零长度数据报；`resolve_ipv4` 经 OS getaddrinfo 取第一个 IPv4 结果，`tcp_connect_host` 解析后连接；临时端口读取、close；`set_recv_timeout`/`set_send_timeout` 设 socket SO_RCVTIMEO/SO_SNDTIMEO；`Ipv4ParseResult` 的 `parse_ipv4` 严格解析 dotted-quad 为 32-bit 值（拒绝非数字、空段、越界、前导零、段数错误并带字节位置），`format_ipv4` 反向格式化；多个 Result 枚举携带 Winsock 错误码） | 仍只有 Windows `ws2_32` ABI 上的 IPv4 TCP/UDP 起步；没有地址列表/多个结果、IPv6、非阻塞/连接超时/取消、地址抽象、TLS、HTTP；`resolve_ipv4` 只保留 OS 解析的首个 IPv4，不是完整 DNS 客户端。socket 收发超时已测 recv 定时返回 WSAETIMEDOUT，不代表连接超时或取消能力。没有新增 C runtime wrapper 或 `vela_llvm_*` 导出，网络逻辑在 Vela 源码里，OS socket ABI 由 `extern c` 直接声明；仍不把它叫作成熟网络库 |
| 并发/同步 | `std.thread` 提供真实 OS 线程、等待/释放句柄的 `join`（入口 `(int) -> None`、无返回值）和 CPU 数；`std.sync` 提供真实互斥锁、可在互斥量上等待的条件变量，以及纯 Vela 有界多生产者/多消费者 word 通道（`channel_new/send/recv/try_send/try_recv/close`、可区分关闭/空/满的枚举结果，close 后先排空再 `RecvClosed`）。条件变量要求谓词循环，通道队列和等待策略在 Vela 中，C 只适配 Win32 OS 原语。`examples/thread.vel` 用新互斥量跑 8 线程共享计数。`async`/`await` 仍是受限 int/None 原型；`std.async` 试验库已删除。 | 没有泛型/强类型通道（消息只是一个 64 位词）、`Send`/`Sync` 静态隔离、所有权/生命周期或线性句柄；无任务作用域、取消/超时、select、读写锁、原子、Future 组合子、poisoning；锁/条件变量/通道 API 是 Windows-only 阻塞原语且要求调用者遵守释放契约；异步状态与类型化返回值还未统一；不再用标准库模块冒充 async 运行时 |
| 随机/哈希/加密 | 无 | 无 PRNG/密码学随机、哈希、HMAC、摘要、密码学原语；不是“以后加几个函数”，需要成熟安全边界 |
| 压缩/归档 | 无 | 无 zlib/deflate、gzip、zip/tar 等 |
| 测试/日志/诊断 | `test` 的少量断言、`print`/`panic` | 无结构化断言失败信息、参数化/过滤/benchmark harness、日志级别/结构/目的地、可观测性 |
| 平台/FFI | `extern c`、`mem` 以及若干运行时包装 | FFI 仅支持标量参数和 `str` 输入，不能返回 `str`/结构；`mem` 的包装目前仍在 C runtime；平台差异没有类型抽象 |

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

1. **先拆 C 运行时**：不先解决 runtime 归属，就把网络、文件系统或容器继续写进 C
   只是在扩大假自举。需要先把语言运行时语义迁到 Vela/其生成的代码，保留极薄平台
   ABI；否则“标准库是 Vela 写的”仍然在吃 C 的字符串、内存和 I/O 内建。
2. **语言支撑**：泛型/关联类型或单态机制、trait/格式化协议、统一的
   `Result<T,E>`/`?`、模块限定名消歧（例如两个 `join`）、导入与可见性、稳定 ABI
   给运行时模块导出符号。
3. **标准库基础**：Unicode 文本 + builder、动态 Vec/Map/Set/Deque、迭代器/算法、
   Reader/Writer/缓冲流、路径/文件系统元数据、错误类型、时间/日历、随机/哈希。
4. **系统库**：TCP/UDP/DNS/地址/超时/取消，随后 TLS/HTTP；证书校验不能省略。
   这些网络逻辑应写在 Vela 运行时/标准库之上，平台调用只是最小 FFI。
5. **生产横向层**：JSON/CSV/TOML、压缩、测试/日志、密码学库及明确的安全审计。

本文件是缺口清单和排序依据，不是“已覆盖所有库”的声明。
