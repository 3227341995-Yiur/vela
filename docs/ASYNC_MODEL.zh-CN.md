# Vela Promise / async-await 设计（已批准方向；实现状态：仅设计）

状态：**设计文档，不是已实现能力的声明。** 本分支当前只有本设计提交；main 的旧
`async`/`await` 玩具实现尚未替换，下面的 API/语义在实现落地前不可用。旧
one-shot `then`/`wait_timeout`/256 线程 worker-pool 方案已丢弃，不保留在本分支历史。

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
- 支持 `async def` 方法：`self` 按值复制，`mut self` 因缺少所有权/Send 规则而拒绝。
- 闭包/lambda 作为回调与普通函数值工作；`async lambda` 语法不支持（记为 gap）。
- Promise 作为局部/参数/返回值/struct 字段；`Array[Promise[T], N]` 暂不支持（数组
  元素 kind 仅限现有标量/struct/enum/str），记为 gap。

## 5. 执行器与 C runtime 债务（诚实说明）

- 编译路径需要单线程 job 调度器与 Promise/observer/handler 状态机；当前规划放在
  `runtime/vela_runtime.h` 的 C 代码中，新增约 10 个核心 `vela_*` 导出 + 2 个
  panic 钩子（替换旧 13 个 worker-pool 导出；旧 legacy future/args/dispatch 导出
  一并清理/报告实际剩余数）。这仍是 C runtime 语言语义债务，不声称 self-host 完成。
- 非阻塞仅指 await 不阻塞 OS 线程等待（它驱动同一线程上的 job 队列）；CPU/阻塞
  `std.sync` 调用仍阻塞整个执行器线程；没有并行、M:N、跨平台或 Send/Sync 检查。

## 6. 实现前置条件与当前 blocker（2026-12-25）

1. **Checker 需要 ty 池以推导泛型结果 U。** 当前 `ck_expr`/`ck_stmt`/`ck_arg_kind`
   不接收 `ty`（只有 `ck_function`/`ck_record_decls` 有）；`then/map` 的返回类型
   取决于回调函数类型 `(T)->U` 的 U，必须把 `ty` threaded 到表达式检查或加入等价的
   typed validation pass，之后才能拒绝错误回调签名并正确绑定 `Future[U]`。
2. **解释器需要任务失败/取消的展开机制。** `interpreter.vel` 是递归树遍历求值器，
   没有 continuation/fiber；旧 async 只是 compiled-only trap。要在解释器实现
   `fail`/取消/拒绝 Promise 且与编译路径同序同值同错，需要为任务失败增加可恢复的
   unwind 标志（在 eval_expr/eval_stmt/enter_call 边界检查）或等价机制，并实现
   Promise/observer/job arena（含闭包回调调用、block_on、FIFO 调度）。
3. 编译路径需要 job 调度器 + LLVM closure-ABI callback invoker + checker 类型规则
   与解释器并行落地。以上为核心闭环必需工作；本分支目前仅提交本设计文档，未提交
   未验证代码。
