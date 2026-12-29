# Vela 并发、同步与最小 FFI 边界（当前切片）

本文只记录**已经实现并有回归测试覆盖**的部分，以及仍然没有建立的安全
性质。当前实现运行在 Windows 的 Win32 线程/锁 ABI 上，不应被描述为已经完成
可移植运行时、M:N 调度或 Rust 式 `Send`/`Sync` 类型系统。

**当前状态（main `2d84e00`，2026-12-29）**：task-37 后 `std.sync`/`std.thread`
业务模块 0 extern、无 unsafe，OS 原语集中在 `std.sys.windows`（`sys/windows.vel`
47 个 `unsafe extern c def` 中的 thread/lock/condvar 9+3 个），经安全 typed
`std.sys` 门面调用；`std.sys` 仍是 std 模块、Windows-only、不是独立 `vela.pkg` 包。
当前公开 API 仍不是安全所有权模型：`std.sync.Mutex`/`Condvar` 是 **Copy typed
handle**（字段私有）且公开 `mutex_to_word`/`mutex_from_word`、
`condvar_to_word`/`condvar_from_word`（把句柄字带过 `(int) -> None` 线程入口的
显式手工契约，不安全）；channel 句柄仍是模块自有堆记录的 **`int` token**；
`std.thread.Thread` 是 Copy typed handle（无公开 word codec），`spawn` 的入口
仍是 `(int) -> None` 单字、`arg: int`，typed handle 无法直接跨线程。无
Send/Sync、RAII/Drop、生命周期或线性类型。**task-38 将重做
`std.sync`/`std.thread`**（RAII/Send-Sync/泛型通道/typed thread spawn），当前
切片不得称为成熟并发模型。

## 1. 已实现的 API

`std.thread` 只负责线程生命周期：

- `spawn(entry: (int) -> None, arg: int) -> Thread`：启动 OS 线程并返回命名 typed
  句柄 `Thread`（字段私有；`thread_valid` 可判断是否有效）。一个线程入口
  只携带一个机器字；具名顶层函数可作为入口，捕获型 lambda 不能跨 C trampoline。
  需要共享的数据通过 `arg` 传 `std.sync` 句柄或指向 `mem` 中记录的地址。
  `Thread` 没有公开的 `to_word`/`from_word`，不能作为 `arg` 传给另一个线程；
  `std.sync` 的锁/条件变量句柄需经显式 word codec 才能跨入口。
- `join(handle: Thread) -> bool`：等待线程结束并释放 OS 句柄；成功后同一句柄
  不再有效，重复 `join` 返回 `False`。普通线程入口没有返回值，带值的任务仍由
  `async def`/`await` 的运行时记录承担；本切片没有把二者合并。
- `cpus() -> int`：可用逻辑处理器数量，供线程池决定规模。

互斥、条件变量和通道从线程模块拆到 `std.sync`：

- `mutex_new() -> Mutex`、`mutex_valid`、`mutex_lock`、`mutex_unlock`、
  `mutex_free`。`Mutex` 是字段私有的 Copy typed handle（包装 OS 句柄字）；无效
  句柄加锁/解锁返回 `False`。当前 Windows 对象是 `SRWLOCK`（非递归，公开契约
  按非递归互斥量使用）。程序负责配对加解锁，且只能在没有其他使用者时释放。
  公开 `mutex_to_word(m) -> int` / `mutex_from_word(word) -> Mutex` 用于把句柄
  字显式带过单字线程入口；伪造/失效字是调用者错误，不是安全边界。
- `condvar_new() -> Condvar`、`condvar_valid`、`condvar_free`、`condvar_wait`、
  `condvar_wake_one`、`condvar_wake_all`。`Condvar` 同样是 Copy typed handle；
  `condvar_wait(cv, mutex)` 必须由持有同一互斥量的线程调用：调用期间原子释放
  锁并阻塞，返回前重新获得锁。**它允许虚假唤醒**，因此调用者必须写成
  `while not predicate { condvar_wait(...) }`。通知是提示，不记住条件；没有
  超时参数。公开 `condvar_to_word`/`condvar_from_word` 作为显式 word codec。
- `channel_new(capacity) -> int`：创建容量由调用者给出的有界通道；channel 句柄
  是模块自有堆记录的 `int` token（0 表示容量非法或分配失败）。容量只受地址空间
  和分配器限制，内部是堆上分配的环形缓冲区，不是固定单槽或编译期固定上限；
  它必须能穿过单字线程入口并存入原始通道记录，因此**仍是 `int`**。每条消息是
  一个 64 位 `int` 词；在语言有泛型之前，不把这种 word channel 伪装成泛型
  `Channel[T]`（task-38）。
- `channel_send` 和 `channel_recv` 阻塞；`channel_try_send` 和
  `channel_try_recv` 不等待。结果分别是
  `SendResult { Sent, SendFull, SendClosed, SendInvalid }` 和
  `RecvResult { Received(value), RecvEmpty, RecvClosed, RecvInvalid }`。
  `try` 满/空与关闭是可区分状态，不用 bool 或特殊消息值冒充。
- `channel_close` 幂等：拒绝后续发送，唤醒所有等待发送者使其得到
  `SendClosed`，并唤醒等待接收者；已经入队的值不会被丢弃。接收者先排空队列，
  然后得到 `RecvClosed`。
- `channel_is_closed`、`channel_len` 用于诊断/状态检查；后者只是瞬时观察。
  `channel_free` 释放环、两个条件变量、互斥量和状态块。

所有资源都不是拥有型对象：`Mutex`/`Condvar`/`Thread` 是字段私有的 **Copy
typed handle**，channel 仍是 **`int` token**；复制句柄不会复制资源，也没有引用
计数、`Drop` 或线性类型。`channel_close` 不隐含释放；调用者必须先关闭、等待
所有可能访问句柄的线程返回，再 `channel_free`。在仍有使用者时释放、加解锁不
属于自己的锁、经 `*(_to_word/from_word)` 伪造句柄或使用失效句柄仍是调用者错误
（use-after-free 可能崩溃）；模块注释和本文不作安全包装器的承诺。typed handle
只是"命名 + 私有字"，不是所有权/生命周期系统（task-38 重做）。

## 2. 通道实现与同步规则

通道的共享状态是一个 72 字节堆块：偏移 0/8/16 保存互斥量和
not-empty/not-full 条件变量，24 是环形单元地址，32 是容量，40/48/56 是
head/tail/count，64 是 closed 标志。句柄和环指针在对象返回给调用者之前只写
一次；从偏移 32 开始的队列字段和环内容只在持有通道互斥量时访问。

发送在锁内循环检查：关闭优先于任何入队；有空位时写入 tail、推进 tail、
增加 count 并 `wake_one(not_empty)`；满时在 `not_full` 上等待。接收同理：
count > 0 时从 head 取值、推进 head、减少 count 并 `wake_one(not_full)`；
否则若已关闭返回 `RecvClosed`，未关闭则在 `not_empty` 上等待。条件变量唤醒
后先重新检查谓词，所以多个生产者争一个空位、多个消费者争一个元素、以及虚假
唤醒都不会导致越界、覆盖或丢失。`channel_close` 在锁内设置标志并
`wake_all` 两个条件变量；缓冲值在关闭后仍可被排空。

这个锁同时提供队列数据的互斥和线程间的可见性顺序：C/OS 的锁取得/释放是
同步点，队列字段不在锁外读写。条件变量本身不保存数据，也不被当作谓词。

## 3. 验证证据

新增的三个原生用例都是真实 OS 线程，不使用忙等生产/消费或单槽状态机：

- `tests/cases/core/sync_condvar.vel`：4 个等待者在互斥量保护的两阶段闸门上
  等待；主线程用 ready 条件变量确认 4 个线程都已进入等待，再设置谓词并用
  `wake_all` 释放全部等待者，最后检查 join 与观察结果。
- `tests/cases/core/sync_channel_mpmc.vel`：3 个消费者先阻塞，3 个生产者各发送
  200 个唯一词，经过容量 3 的有界队列；主线程先 join 生产者，再关闭通道，
  最后 join 消费者。检查 6 个线程全部 join、恰好 600 条被接受和接收、总和为
  659700，覆盖空/满边界上的阻塞、重复唤醒和多对多竞争。
- `tests/cases/core/sync_channel_close.vel`：覆盖空、满、关闭后拒绝发送、
  关闭后排空、幂等关闭；还让容量 1 的满通道上 4 个发送者阻塞，再用
  `wake_all` 使它们全部以 `SendClosed` 返回并 join，验证关闭不会留下睡眠线程。
- `examples/thread.vel` 通过 `thread_library` 用例：3 个真实 OS 线程共享一个
  容量 32 的有界通道，先入队 6 个任务、每个工人取 2 个平方后回送；主线程
  join 全部工人后收齐 6 个结果、总和 91，覆盖线程创建/join 与通道作为任务和
  结果队列。互斥量与条件变量的行为仍由上面的原生同步用例单独覆盖。

用例在 manifest 中登记为 `native`，不宣称解释器能执行宿主线程调用。

## 4. 尚未完成的隔离性质

- **没有静态 `Send`/`Sync`。** `int` 句柄、`mem` 地址和普通 `int` 无法在
  类型层区分；任意线程都可以收到共享地址，且 `mem.load_i64`/`store_i64`
  可以绕开锁。本切片提供正确的显式同步原语，不提供线程安全证明。
- **没有所有权/生命周期（task-38）。** `Mutex`/`Condvar`/`Thread` 是 Copy typed
  handle、channel 是 `int` token；句柄可复制，`*_free` 不消费句柄；没有 RAII/
  `Drop`、作用域任务组、取消、超时、poisoning、`detach` 或自动清理。关闭一个
  仍被并发访问的通道、在等待者存在时释放互斥量/条件变量都是程序错误。
- **typed handle 仍不完整（task-38）。** `Mutex`/`Condvar` 公开
  `to_word`/`from_word`（手工跨线程契约，不安全）；channel 仍只传 `int` token；
  `std.thread` 仍只有 `(int) -> None` 单字入口，`Thread` 无公开 codec、typed
  handle 无法跨线程；无泛型通道、`Send`/`Sync`、RAII 或 typed thread spawn。
- **通道只传一个 64 位词。** 没有泛型、关闭后发送错误载荷、选择器、异步
  `recv` 或多通道等待；需要传结构体时必须自行构造线程安全的共享记录。
- **平台与调度。** 底层是 Win32 的 `CRITICAL_SECTION`/`CONDITION_VARIABLE`
  和每任务一个 OS 线程，不是跨平台封装或 M:N 调度；没有公平性、优先级继承
  或尾延迟保证。
- **与 `async/await` 尚未统一。** 普通线程入口没有返回 `Result`；带值的异步
  路径仍是原有 int/None 记录，不能把两者的句柄互换。

**task-38** 将重做 `std.sync`/`std.thread`：RAII/作用域句柄、静态 Send/Sync、
泛型通道、typed thread spawn；还需类型化任务、取消与超时、关闭/错误传播和跨
平台 OS 抽象（P2.3/P2.5）。在这些完成前，不应该把当前切片称作成熟并发模型。

## 5. 本轮最小 FFI 边界

通道队列、等待谓词、循环、关闭和资源清理全部在 `library/std/src/sync/mod.vel`
的 Vela 代码里；task-37 后该模块 0 extern、无 unsafe，经 `std.sys` 安全门面
调用 `sys/windows.vel` 中的 OS 原语。最初的 C 侧内容只有 Win32 条件变量 OS 适配符号；task-27
（team/shos，2026-12-26）已把全部 12 个 OS 并发适配器（线程 spawn/join、锁 4、
条件变量 5、cpu_count）从 `runtime/vela_llvm_runtime.c` 的 C 导出移走，改由 LLVM
后端为每个模块生成 internal helper `vl$os_*`（`ll_emit_os_helpers`），`std` 仍声明
`vela_thread_spawn`/`vela_lock_*`/`vela_cond_*`/`vela_cpu_count`，后端按符号名把它们
重定向到这些 helper；C 运行时不再导出这 12 个名字：

| Vela 侧声明 | 生成的 helper | 最小 OS 动作（Win32） |
|---|---|---|
| `vela_thread_spawn(fn, arg)` | `vl$os_spawn` + `vl$os_tbody` | `malloc(16)` 存 {fn,arg}，`CreateThread(NULL,0,tbody,rec,0,NULL)`；tbody 释放记录后以 `void(i64)` 调入口并返回 0 |
| `vela_thread_join(h)` | `vl$os_join` | `WaitForSingleObject(h, INFINITE)`；仅 `WAIT_OBJECT_0` 才 `CloseHandle`，否则 0 |
| `vela_lock_new()` / `vela_cond_new()` | `vl$os_new` | `malloc(8)` + 一个零字（`SRWLOCK_INIT` / `CONDITION_VARIABLE_INIT`，均无初始化入口） |
| `vela_lock_enter/leave(h)` | `vl$os_acquire` / `vl$os_release` | `AcquireSRWLockExclusive` / `ReleaseSRWLockExclusive` |
| `vela_lock_free(h)` / `vela_cond_free(h)` | `vl$os_free` | 零句柄→0；否则 `free(h)`→1（不替调用者等待/检查活跃等待者） |
| `vela_cond_wait(cv, lock)` | `vl$os_wait` | `SleepConditionVariableSRW(cv, lock, INFINITE, 0)`，无限等待并按 OS 语义重获 SRW 锁 |
| `vela_cond_wake_one(cv)` / `vela_cond_wake_all(cv)` | `vl$os_wake_one` / `vl$os_wake_all` | `WakeConditionVariable` / `WakeAllConditionVariable` |
| `vela_cpu_count()` | `vl$os_cpu` | `GetSystemInfo` 后读 `dwNumberOfProcessors` |

这些都是平台同步原语适配，不在 C 或 helper 里实现通道、谓词、队列或调度策略。
锁对象由旧 `CRITICAL_SECTION`（可重入）换为 Win32 `SRWLOCK`（非递归）：`std.sync`
文档一直把“non-recursive discipline”写成契约，本切片按 lead 指定沿用
SRWLOCK/CONDITION_VARIABLE，锁所有权/互斥语义按该契约保持；其余零值失败值、
1 成功值、wait/wake/join 返回契约与旧 wrapper 相同。句柄在当前 Windows x64 ABI 上
是 64 位不透明地址，跨平台时应由实现内部规定，不能由普通 Vela 程序解引用。

`extern c` 的既有编译器限制仍然是标量参数/返回值，`str` 仅作为输入；函数值
传给整数参数是现有线程 trampoline 的窄口，仍不是经过审计的通用回调能力。
（历史：上述 `runtime/vela_llvm_runtime.c` 已在 P0 完全自举收口删除；这些 OS
适配器仍由 LLVM 每模块生成的 `vl$os_*` internal helper 承担。）本轮当时的 main
上普通模块仍能声明 `extern c`；此后 task-13 的 `unsafe` 边界切片
（worktree `team/ffi`，见 [FFI_BOUNDARY.zh-CN.md](FFI_BOUNDARY.zh-CN.md)）把声明
改成 `unsafe extern c def`、把 extern 调用限制在 `unsafe def` / `unsafe { ... }`
上下文，本模块的 `vela_lock_*`/`vela_cond_*` 声明与包装函数已迁移为该写法（公开
签名与行为不变）。OS 句柄仍只是 `int`：类型化句柄、生命周期与资源契约仍缺，
因此**仍然没有**声称 FFI 边界已完整安全化。
