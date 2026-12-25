# Vela Promise / async-await 设计（已批准方向；实现状态：核心闭环已落地）

状态（2026-12-25）：第 1–3 节的共享 Promise / 单线程 FIFO 执行器、`Future[T]` /
`Promise[T]` 类型、`Error` / `fail`、`then`/`map`/`flat_map`/`recover`、`block_on`
与 `async def main` 根入口已在**解释器和 LLVM 编译路径同时实现**并通过 parity
测试。旧 one-shot 线程/worker-pool 方案已从 `async` lowering 中移除；`wait_timeout` /
`future_is_done` 轮询与具名回调约束均不存在。结构化取消 / `TaskGroup`、async 方法和
`async lambda` 是第 3/6 节明确记录的后续 gap，不在本 commit 中冒充完成。

## 0. 用户速查：`async def` / `await` / `block_on`

```vela
async def double(x: int) -> int {
    return x * 2
}

async def main() -> None {
    p: Future[int] = double(21)   # 调用只入队任务，立刻返回 Future[int]
    print(await p)                # await 解包为 int：42
}
```

- `async def f(...) -> T` 的声明返回类型是结果值 `T`；调用表达式得到 `Future[T]`
  （`Promise[T]` 是同义拼写）。`async def main() -> None` 作为根任务自动经
  `block_on` 启动并驱动队列到静止。
- `await p` 只在 `async def` 体内使用：已结算直接取值/抛错，未结算则驱动同一线程的
  FIFO job 队列直到 `p` 结算。**`await` 是主要用法**，写异步代码不需要回调风格。
- 在同步 `def main() -> None` 或普通同步函数中，用显式边界
  `v: int = block_on(p)` 取结果；`block_on` 不能在 async 任务或 handler 回调里重入。
- 回调是普通 Vela 函数值：lambda、按值捕获的闭包、具名 `def`、函数类型参数/局部变量。
  例如 `factor: int = 4; m: Future[int] = map(p, lambda(x: int) -> int: x * factor)`。
  捕获是创建时的值快照；handler 始终由 FIFO 队列入队执行，绝不在注册或结算点内联。
- `fail("msg")` 仅在 `async def` 体内拒绝当前任务；`recover(p, on_err)` 或
  `then(p, on_ok, on_err)` 的 `Error` 回调可用 `error_kind(e)`、`error_line(e)`、
  `error_message(e)` 读取原因。`Error` 当前携带 kind/行号/消息，根诊断会打印源文件位置。

## 1. 模型：共享 Promise + FIFO job

`async def f(...) -> T` 返回一个**共享、单次结算、多观察者**的 `Future[T]`
（`Promise[T]` 同义）。`await p` 解包为 `T`；Promise 不消费句柄，多个
`await`/`then` 可同时观察同一个 Promise。

执行器是单线程、FIFO job 队列，没有 worker pool，也不阻塞 OS 线程等待：
- 调用 `async def` 只创建任务并**入队 START job**，返回 pending Promise；函数体在
  START job 执行时运行。
- `then`/`map`/`flat_map`/`recover` 在源 Promise 结算时只入队 HANDLER job；
  源已经结算时注册 handler 同样立即入队，**绝不内联调用**。
- 结算时按观察者注册顺序（FIFO）入队所有等待者与 handler job。
- 为避免解释器需要栈式 continuation，本设计选择**可重入 drain 的 await**：
  - `await` 已结算 Promise 直接返回/抛出（不产生 job）；
  - `await` pending Promise 时，当前执行栈驱动 job 队列 FIFO，直到该 Promise 结算，
    然后返回/抛出。驱动期间执行的 handler 仍只能通过 job 队列，不在结算调用点内联。
  - `block_on(p)` 是唯一显式同步边界：驱动 job 队列到静止（包括 p 结算后入队的
    handlers），再返回 `p` 的 T 或根 panic。`async def main` 的入口等价于
    `block_on(main())`。`block_on` 不可在 async 任务/回调内重入。
- 该模型由编译路径的单线程 job 执行器与解释器的显式 Promise/job 表+同步重入求值
  共同实现，使用同一组 parity 测试要求相同顺序、值、错误与多观察者行为。它是
  协作式、单线程的第一版执行器；不是并行/M:N/Send-Sync/跨平台运行时。

## 2. 类型与组合子

- `Future[T]`/`Promise[T]` 是内建单参数类型；`Error` 是不透明内建类型。
- 回调是任意 Vela 函数值：`lambda(...) -> U`、按值捕获的闭包、具名顶层 `def`、
  函数类型参数/局部变量。checker 从函数类型签名读取参数与返回类型并验证。
- `then(p: Future[T], on_ok: (T) -> U, on_err: (Error) -> U) -> Future[U]`：
  成功调用 on_ok(T)，失败/取消调用 on_err(Error)；两者都返回 U。返回新的
  `Future[U]`，与 p 的结算类型无关。on_ok 返回 `Future[U]` 的情况由 flat_map 表达，
  `then` 不做隐式展平，因此不会产生 `Future[Future[U]]`。
- `map(p: Future[T], on_ok: (T) -> U) -> Future[U]`：成功变换为 U；失败/取消在
  返回的 Future[U] 上原样传播。
- `flat_map(p: Future[T], on_ok: (T) -> Future[U]) -> Future[U]`：成功回调返回
  Future[U]，结果 Promise adopt 该 Future 的最终结果/错误（展平，不是
  Future[Future[U]]）；失败/取消传播。
- `recover(p: Future[T], on_err: (Error) -> T) -> Future[T]`：失败/取消时调用
  on_err 得到替代 T；成功直接传值。`then` 的 on_err 返回 U 可同时恢复并变换类型。
- 回调的 lambda/闭包按值捕获状态；编译路径通过 closure-ABI invoker 调用，解释器
  通过 K_FN 闭包环境调用。类型不匹配、错误 arity/结果类型在编译期拒绝。

## 3. 错误与取消

- `Error` 是类型化拒绝原因：`error_kind(e) -> int`（0=rejected，1=cancelled）、
  `error_line(e) -> int`、`error_message(e) -> str`。普通失败保留消息/文件/行号；
  取消使用独立的 cancelled 错误种类，可由 `recover`/`on_err` 显式处理。
- `fail(msg)` 显式中止当前 async 任务并以 Error 拒绝其 Promise（仅 async 函数体
  合法）；未观察的拒绝在 `block_on`/根入口打印原始错误并退出 2。
- 取消与结构化 scope 作为第二个 commit：`cancel(p) -> bool` 协作式请求；取消已
  排队未开始的任务立即拒绝为 cancelled；运行任务在下一个 await 观察点中止并级联
  到它创建的子任务；`TaskGroup`（`group_new/adopt/cancel/wait`）显式 adopt 子任务、
  取消全部、等待全部，首个失败/取消沿 group completion 传播；父任务取消级联到它
  创建的 group，任务正常结束前等待自己创建的 group（Swift 式结构化 scope）。

## 4. 同步边界与语言功能

- `await` 仅 async def 体内；`block_on(p)` 只在非 async 代码中合法（checker +
  运行时均拒绝重入）。不提供 `wait_timeout`/`future_is_done` 轮询 API，也不设 join。
- `async def` 参数在调用点按值捕获（`mut` 参数被 checker 拒绝）；异步方法是后续
  gap，checker 以明确消息拒绝，不生成错误的 ABI。闭包/lambda 作为回调与普通函数值
  工作；`async lambda` 语法不支持（记为 gap）。
- `Future[T]` / `Error` 可作为局部/参数/返回值/struct 字段；`Array[Promise[T], N]`
  暂不支持（数组元素 kind 仅限现有标量/struct/enum/str），记为 gap。

## 5. 执行器与 C runtime 债务（诚实说明）

- 编译路径的 job 调度器与 Promise/observer/handler 状态机在
  `runtime/vela_llvm_runtime.c` 中，新增 13 个 `vela_*` 导出：
  `promise_new`、`promise_fulfill`、`async_start`、`future_await`、`async_fail`、
  `then`、`map`、`flat_map`、`recover`、`block_on`、`error_kind`/`error_line`/
  `error_message`。LLVM 为每个 `async def` 生成 runner、为每个组合子注册点生成
  closure-ABI handler trampoline；payload 在边界上按编译期字节大小复制，闭包仍是
  普通 Vela 函数值。解释器有独立的 Vela 表实现（`af_*`），不依赖 C runtime。
- 旧的 legacy future/args/dispatch **导出**（`vela_future_start`/`wait`、`vela_args_*`、
  `vela_disp0..4`）已从 `runtime/vela_llvm_runtime.c` 的链接符号面移除，新的 async
  lowering 不再调用它们。仍保留的 `vela_thread_*` / lock / cond 是同步 `std.thread`
  特性而非 async 执行器。诚实债务：`runtime/vela_runtime.h` 中旧的
  `vela_impl_future_*` / `vela_impl_args_*` / `vela_impl_disp*` 静态实现尚未物理删除
  （已无导出、无调用者），属于后续 C runtime 清理，不声称 self-host 或零遗留完成。
- 非阻塞仅指 await 不阻塞 OS 线程等待（它驱动同一线程上的 job 队列）；CPU/阻塞
  `std.sync` 调用仍阻塞整个执行器线程；没有并行、M:N、跨平台或 Send/Sync 检查。

## 6. 已落地范围与诚实 gap（2026-12-25）

- **已实现**：`async def`/`await`/`Future[T]`/`Promise[T]`；`then`/`map`/`flat_map`/
  `recover`；`Error` + `error_kind`/`error_line`/`error_message`；`fail`；`block_on`；
  `async def main` 根入口；lambda/闭包/具名 def/函数类型参数回调；多观察者共享
  Promise；handler 始终由 FIFO 队列入队执行（即使源已结算）。按值捕获的局部变量、
  helper 返回的闭包用作回调及 rejection 上的捕获回调由 `async_closure` 的
  compiled+interpreted parity 覆盖。
- **类型范围**：T/U 支持具体标量、`str`、`struct`、`enum` 和 `None` 载荷；嵌套
  `Future[Future[T]]`、把数组/函数类型作为异步载荷、`Array[Future[T], N]` 由
  checker 拒绝或记录为 gap。函数类型的回调签名比较、`Future` 赋值/返回兼容性和
  `block_on`/`fail` 的位置检查由 `checker.vel` 末尾的 typed async pass 完成，并把
  推导出的 packed 结果写入调用节点 `NT_TY` 供两个后端读取。
- **错误处理**：普通失败保留消息与行号；取消种类 1 已保留在 `Error`/runtime 协议
  中但尚无取消 API。`block_on` 根拒绝打印诊断并以状态 2 结束；解释器经 `afail`
  显式传播（与 `?` 的 `unwind` 分开），编译路径经 runtime `longjmp` 到当前任务
  job frame，二者都让任务 Promise reject 而不是刺杀进程。
- **未实现（后续 commit，不声称完成）**：`cancel(p)` / `TaskGroup` 结构化取消级联；
  async 方法；`async lambda`；并行/M:N/跨线程 Send-Sync；`Array[Future[T], N]`；
  self-host runtime。错误行号目前取 `fail(...)` 调用所在源行；取消级联和 TaskGroup
  的完整契约仍以第 3 节为设计目标，而不是本 commit 的已宣称能力。
