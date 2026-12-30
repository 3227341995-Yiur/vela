# Vela Promise / async-await 设计（实现状态：核心 + 取消/结构化 TaskGroup 已落地）

状态（2026-12-26）：共享 Promise / 单线程 FIFO 执行器、`Future[T]` / `Promise[T]`、
`Error` / `fail`、`then`/`map`/`flat_map`/`recover`、`block_on`、`async def main`、
`cancel(p)` 协作取消与 `TaskGroup`（`group_new/adopt/cancel/wait`）已在**解释器和
LLVM 编译路径同时实现**并通过 compiled+interpreted parity 测试。旧 one-shot
线程/worker-pool 方案与 `wait_timeout` / `future_is_done` 轮询均不存在。async 方法与
`async lambda` 仍是第 4/6 节明确记录的受限 gap（checker 拒绝/无语法），不被本阶段
冒充完成；C runtime 债务见第 5 节。

**状态更新（main `6590f11`，2026-12-30；safe-refs 第二切片 + 缓存 + size 档 + 脚本源码减半）**：
异步核心/取消/TaskGroup 结论不变；
第 5 节提到的 C runtime 已在 P0 完全自举收口中删除（C/C++ 跟踪源 0、`runtime/`
删除、C 运行时导出 0；async/Promise 执行器与 `vl$*` helper 由 Vela 源码/LLVM
生成码承担，源码当前位于 `compiler/pkgs/llvm_backend/src/`，编译器为 **9 包、
40 个库模块** workspace：core、lexer、syntax、sema、interp、llvm_shim、
llvm_sys、llvm_backend、driver；验证为 **570/0（1,010 captures）、fixpoint
54,736,467、1,281 tracked files**）。当前 async 仍是**单线程协作式 FIFO**，无
Send/Sync、M:N 并行、async 方法/async lambda；`std.thread` 仅 `(int) -> None`
单字入口、typed handle 不能安全跨线程、`join` 为 `unsafe def`；`std.sync` 的
`Channel` 已由 safety-api（`7ea5821`）改为不透明 typed handle（私有 int raw、
无安全 codec；`channel_to_word/from_word` 与 mutex/condvar codec、free/unlock/
wait 为 `unsafe def`），但 `Mutex`/`Condvar` 仍是 Copy typed handle、无
RAII/Drop/guard、`Mutex<T>`+poisoning、Send/Sync、泛型通道、typed thread spawn、
M:N 仍由 task-38 重做（未完成）。safe-refs 第一、第二切片（`c79dbc7`/`de21926`）
合入 `&T`/`&mut T`、保守词法借用检查、返回引用+单输入生命周期省略、重借用、
复合赋值、通过引用调方法，但无 async/Send/Sync 引用、无与 raw pointer/FFI 的
转换，不改变 async 结论。长期运行记录回收/GC、task-local 取消等仍缺；
task-25（完整内存/安全引用模型）仍 in_progress/未完成（无 NLL/显式 `'a`/引用
字段聚合/切片/Drop/provenance，不可宣称比 Rust 安全）。task-25 完成前不得声称
内存安全或生产成熟。构建/测试有仅 Vela 的内容哈希缓存（`f777fa3`，热实测
（`team/scripts-core` 分支）`build\build.exe -Quiet` 0.78–1.1s、热全量测试
1.0s；经未改 PowerShell stage0 `tools\build.ps1 -Quiet` 热全量 3.3s，未达
100×/2.5s）；size 档 `01d8e3f` 二进制未达减半（compiler 4,976,128 B −40.85%、
seed 1,767,303 B −35.03%、vela-pkg.exe 345,600 B）；**脚本源码已减半**
（`88165cd`/`6590f11`：四项 5,636 行/203,676 B → 2,717 行/99,734 B，48.2% 行/
49.0% 字节；非代码量减半：纯代码行 4,744→2,698 −43.1%，注释 572→19、空行
320→0、2 空格缩进）。详见 ROADMAP 与 FEATURE_GAP_MATRIX。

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
- `cancel(p)` 是协作取消请求：返回 true 表示请求被记录（目标仍 pending），已结算返回
  false；排队任务**立即**以 kind=1 的 cancelled Error 拒绝且函数体永不运行，运行中
  任务在下一个 `await` / `group_wait` 或任务结束点观察并中止，子任务与自有 group 被级联。

```vela
async def main() -> None {
    p: Future[int] = work()
    requested: bool = cancel(p)
    r: Future[int] = recover(p, lambda(e: Error) -> int: error_kind(e))
    g: TaskGroup = group_new()
    group_adopt(g, work())
    group_wait(g)          # 等待全部；首个失败/取消向当前任务传播
    print(requested, await r, "\n")
}
```

- `TaskGroup` 是显式的 Swift 式结构化 scope 句柄：`group_adopt(g, p)` 显式收编子
  Future，`group_cancel(g)` 协作取消全部，`group_wait(g)` 等待全部；未显式 wait 的
  group 也会由创建它的任务在正常完成前等待。`group_wait` 只能写在 `async def` 内；
  同步 `block_on` 边界仍只属于同步调用方。错误种类用 `error_kind(e)` 区分：0 普通失败，
  1 取消。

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

## 3. 错误、取消与结构化 TaskGroup（已实现）

- `Error` 是类型化拒绝原因：`error_kind(e) -> int`（0=rejected，1=cancelled）、
  `error_line(e) -> int`、`error_message(e) -> str`。普通失败保留消息/行号；取消使用
  独立的 kind=1 Error，消息为 `"cancelled"`，行号取首次 `cancel`/`group_cancel` 请求
  （group 首错自动取消兄弟时取首个错误的行号）。`recover`/`then` 的 on_err 收到该
  Error 后可显式恢复或变换；`map`/`flat_map` 原样传播；同一 cancelled Future 可被多个
  观察者读取，取消不会把 Error 变成不可捕获的 panic。
- `fail(msg)` 显式中止当前 async 任务并以 kind=0 Error 拒绝其 Promise（仅 async
  函数体合法）；未观察的根拒绝在 `block_on`/根入口打印原始消息并退出 2。
- `cancel(p: Future[T]) -> bool` 是协作请求，不是线程抢占：
  - 取消 queued 未开始的任务：Promise **立即**以 cancelled Error 拒绝，观察者回调仍只
    入队 FIFO job；START job 留在队列中但观察到 Promise 已结算后跳过，函数体永不运行。
    首次返回 true，已结算后再取消返回 false。取消 queued 任务不会释放其已捕获参数
    cell 以外的任何 Vela 资源（解释器 arena / C runtime 见第 5 节）。
  - 取消 running 任务：置 cancel 标志并创建/复用一个 cancelled Error，立即级联取消它
    创建的所有子任务与自有 TaskGroup；任务本身在下一个 `await`（进入 await 前、每驱动
    一个 job 后）或结构化结束点中止。若 await 的 Future 刚好在同一 job 中成功，取消
    仍优先：运行中任务不会在取消请求之后继续消费成功结果。任务尚未到达观察点时，
    显式 `fail` 的 kind=0 错误可先中止它；已在 body 返回后到达的取消由结束点拒绝。
  - 取消非任务的 pending 派生 Future（map/then/flat_map/recover 的结果）：该 Future
    立即以 cancelled Error 拒绝，上游任务不因此停止；其已注册回调若目标已结算会被
    跳过，避免二次结算。要传播到上游任务应保留 async def 返回的 Future 或 TaskGroup
    的成员句柄。
  - 取消运行的父任务时，其自有 group 立即 `group_cancel`，其创建的子任务递归级联；
    取消期间新创建的子任务/自有 group 继承取消状态（queued 子任务立即拒绝，新 group
    标记 cancelled，新 adopt 的子项立即取消）。
- `TaskGroup` 是内建不透明 `TaskGroup` 类型（i64 句柄）与四个内建操作：
  - `group_new() -> TaskGroup`：在当前运行任务下创建 scope 并登记为该任务自有 group；
    在任务外创建时没有 owner，不会自动等待，只能显式操作（`group_wait` 仍被 checker
    限定在 async 体内）。
  - `group_adopt(g, p: Future[T]) -> None`：把一个 Future（通常是 async def 任务）
    收编进 group；登记内部 FIFO 完成观察者并增加 pending。可收编已结算 Future（其
    完成观察者 job 会按 FIFO 入队处理）。group 已取消/已记录首错时，新 adopt 的 pending
    项立即被取消。类型检查要求 Future[T] 的 T 为具体值类型。
  - `group_cancel(g) -> bool`：若 group 仍有 pending 子项则记录取消并逐个协作取消，
    返回 true（仍 pending 时重复调用也是 true）；没有 pending 子项返回 false。子任务
    若忽略取消并正常完成，group 不会凭空失败——取消是协作的，首错/取消沿完成传播。
  - `group_wait(g) -> None`（仅 async def 内）：驱动同一 FIFO job 队列直到 group 全部
    子项完成（先等完再做取消/错误判断，符合 Swift scope 清理）；然后按 group 首个
    failure/cancelled Error 抛回当前任务；若 group 无错误但当前任务本身已 cancel_requested，
    则以当前任务的 cancelled Error 中止。当前任务在等待期间被取消会先级联 group，再
    等所有子项完成，最后传播取消；不会留下未等待的子任务。
  - **首错/取消传播**：group 中第一个以 Error 拒绝的子项被记录为 `first_error`（不覆盖），
    并立即取消其余 pending 兄弟（queued 立即拒绝，running 在下一 await 中止）。当
    pending 归零，group 完成；`group_wait`/父任务完成点传播该 first_error。后续错误
    不会替换首错，但各子任务自己的 Future/observer 仍可各自 recover。
  - **父任务结构化完成**：任务正常返回前等待其创建的全部 group；若任一 group 有
    first_error，则以首错拒绝父任务 Promise 而非返回 body 结果；若 body 已失败/取消，
    仍先取消并等待自有 group（清理），再保留 body 的既有错误。根 `async def main` 同样
    遵守，故 `block_on`/根入口只在任务结构化清理完成后结算。解释器与编译路径用同一
    FIFO 状态机与相同 Error 种类/消息；结构化测试见 `async_cancel`、`async_group`。

## 4. 同步边界与语言功能

- `await`、`group_wait` 仅 async def 体内；`block_on(p)` 只在非 async 代码中合法
  （checker + 运行时均拒绝重入）。`cancel`/`group_new`/`group_adopt`/`group_cancel`
  可在 async 体内、同步辅助函数或回调中调用（取消目标和 group 状态由句柄/任务记录
  决定）；`group_wait` 是任务的结构化挂起点，故不允许在同步函数/闭包中偷用。
- `async def` 参数在调用点按值捕获（`mut` 参数被 checker 拒绝）；async 方法仍是
  后续 gap，checker 以明确消息拒绝（不生成错误 ABI）。设计理由：方法的接收者按值/
  引用所有权、`self` 在任务启动时的捕获规则、以及 trait/泛型实例化后的 async 方法
  分发尚未定稿；把它们硬塞进自由函数 runner 的闭包环境会造成与所有权/可变性模型
  冲突的隐式拷贝，因此当前明确拒绝而不是半实现。
- `async lambda` 无语法支持（记为 gap）：lambda 的 `inasync=0`，不能在 lambda 体内
  `await`/`group_wait`；回调是普通同步函数值，可在其中创建/取消任务或返回 Future，
  但异步闭包 ABI、返回类型与取消捕获需要单独设计，避免发明不一致的 `async |...|`
  规则。
- `Future[T]` / `Error` 可作为局部/参数/返回值/struct 字段；`TaskGroup` 是 i64
  句柄，可作为局部与同步辅助函数参数/捕获值传递，但不作为 Future 载荷或 `None`
  替代品。`Array[Promise[T], N]`、`Future[Future[T]]`、`Array[Future[T], N]` 暂不支持
  （数组元素 kind 仅限现有标量/struct/enum/str），记为 gap。

## 5. 执行器生成状态与剩余运行时债务（诚实说明）

- 编译路径的 job 调度器、Promise/observer/handler 状态机、任务树、取消级联与
  TaskGroup 已全部生成进每个模块的 `vl$...` internal helper
  （`compiler/src/llvm_backend.vel` 的 `ll_emit_async_helpers`）：队列/frame/深度/
  源文件名/当前 task 是模块私有 `vl$async_*` globals；`vl$promise_fulfill`/
  `vl$future_await`/`vl$block_on`/`vl$task_ctl` 与全部 `va_*` 语义都是生成 IR，
  C 侧没有任何 async runtime 导出或 wrapper 改名（`runtime/vela_llvm_runtime.c`
  现为 46 行迁移说明、0 导出）。LLVM 仍为每个 `async def` 生成 runner、为每个组合子
  注册点生成 closure-ABI handler trampoline，payload 在边界上按编译期字节大小复制，
  闭包仍是普通 Vela 函数值。解释器有独立的 Vela 表实现（`af_*`），不依赖生成执行器
  或 C runtime。
- task-18 把取消/group 的 5 个导出合并为单一 `vela_task_ctl(op,a,b,c)`，并把
  `error_kind`/`error_line`/`error_message` 三个导出移到生成 IR 直接读取 Error 的固定
  四字布局（`kind,line,msg,len`）；**async 执行器 C 导出从 13+5=18 个降到 11 个**：
  `vela_promise_new`、`vela_promise_fulfill`、`vela_async_start`、`vela_future_await`、
  `vela_async_fail`、`vela_then`、`vela_map`、`vela_flat_map`、`vela_recover`、
  `vela_block_on`、`vela_task_ctl`。`vela_promise_fulfill` 同时是任务的结构化完成钩子
  （等待自有 group/首错传播后才结算）；`vela_task_ctl` 的 op 0..4 依次为
  cancel/group_new/group_adopt/group_cancel/group_wait。源文件诊断位置设置
  `vela_async_set_file` 不属于 Promise 执行器导出。
- team/shasync（2026-12-26）把执行器前端 8 个 C 导出迁入 LLVM 生成码：
  `vela_async_set_file`、`vela_promise_new`、`vela_async_start`、`vela_async_fail`、
  `vela_then`、`vela_map`、`vela_flat_map`、`vela_recover` 不再由
  `runtime/vela_llvm_runtime.c` 导出，改为每模块生成的 internal helper `vl$...`
  （`ll_emit_async_helpers`）；队列头尾/活动 frame/深度/源文件名/当前 task 改为生成
  模块的 6 个 external `vl$async_*` globals（`ll_async_globals`），C 半边 extern
  引用。C 只保留等待/完成半边：`vela_promise_fulfill`、`vela_future_await`、
  `vela_block_on`、`vela_task_ctl`。生成的 `vl$async_raise` 把错误写到
  `frame->pending`（word 33）后 `longjmp` 进入 C `va_run_job` 的 `_setjmp`；无 frame
  时打印同样的 unhandled async rejection panic 并 exit(2)。raw async 导出 12→4，
  总 C 导出 17→9（`vela_llvm_*` 仍 5）；记录布局、handler FIFO 不内联、取消/
  TaskGroup、Error kind/line/message 语义不变；详见 `RUNTIME_SELFHOST.zh-CN.md` 的
  team/shasync 节。
- team/shasync2（2026-12-26）把最后 4 个 async/Promise C 导出
  （`vela_promise_fulfill`、`vela_future_await`、`vela_block_on`、`vela_task_ctl`）
  连同等待/完成半边、observer/job runner（`_setjmp` frame）、取消级联与 TaskGroup
  记账全部迁入 LLVM 生成码，无 C 导出/wrapper 残留；`_setjmp`/`longjmp` 是仅剩的
  UCRT ABI 调用：`_setjmp` 声明 `returns_twice`，x64 下它是 `__intrinsic_setjmp`，
  隐藏第二参数是调用者 RSP（存入 `jmp_buf` 的 Frame 字，`longjmp` 的 unwind 路径
  会校验它），生成代码用 `llvm.stacksave.p0` 传入，与 cl 的 `mov rdx, rsp` 一致；
  队列/帧/深度等 6 个 `vl$async_*` globals 已从 external 改为模块私有。
  任务/取消/TaskGroup/Error/block_on 语义与原有测试 golden 逐字节一致；另修正了
  原 C 半边若干错误消息硬编码长度与真实字符串不符（截断/越界读）的问题，生成码使用
  真实字节长度。详见 `RUNTIME_SELFHOST.zh-CN.md` 的 team/shasync2 节。
- task-18 同时合并 main `4a968b7` 的 selfhost/FFI 切片：7 个 raw memory 导出
  （alloc/release/load/store/copy）迁入 LLVM 生成的 `vl$mem_*`，raw 33→26、
  `vela_runtime.h` 1556→1269 行、`vela_llvm_runtime.c` 764→718 行；在其之上
  task-18 再把 raw 26→24（async/Promise 12 = 执行器 11 + `vela_async_set_file`，
  加 thread/lock/condvar/cpu 12）。最终导出面 **12 个 `vela_llvm_*` + 24 个 raw
  `vela_*` = 36**，`vela_llvm_runtime.c` 1057 行、`vela_runtime.h` 1269 行。
  合并 FFI `unsafe` 边界（`unsafe def`/`unsafe {}`）与取消/TaskGroup 后重建原生
  seed `2,341,257` 字节；`tools/build.ps1 -RegenerateSeed` fixpoint
  **45,379,506 bytes identical**，完整套件与 FFI/digests 同最终 seed 验证。
- 旧的 legacy future/args/dispatch **导出与头文件静态 helper**（`vela_future_start`/
  `wait`、`vela_args_*`、`vela_disp0..4`、`vela_impl_future_*`、`vela_impl_args_*`、
  `vela_impl_disp*`）已从 runtime 与 `vela_runtime.h` 物理移除。`runtime/vela_runtime.h`
  仍为 C shim 保留 static helper 与 `vela_str` ABI 类型；截至 team/shasync2，
  `vela_llvm_*`/raw `vela_*` 导出已为 0，`vela_runtime.h` 已清到 37 行（仅 `vela_str`
  ABI + `vela_str_lit`，无 static 语义 helper）；`vela_llvm_shim.c/.h`（LLVM-C/CRT
  边界）与预编译 seed 仍在，不声称完整自举或完整内存模型。
- 资源模型诚实说明：生成执行器的 Promise、task、group、observer、Error 记录（malloc/
  calloc）在进程生命周期内不回收（arena-like，无 GC/引用计数）；queued 取消会释放其 START job 的
  env 并跳过 body，但不会归还已分配的 Promise/task/Error 内存。解释器有固定表上限
  （Promise 4096、observer 8192、error 4095、job ring 8192、task 4096、TaskGroup 1024）
  并在越界时给出明确 trap；`async_cancel` 的 64 个 queued 取消压力用例验证跳过与清理
  秩序，但这不是内存安全/零泄漏证明。长期运行程序与 M:N 需要后续回收/任务本地存储
  设计。
- 非阻塞仅指 await/group_wait 不阻塞 OS 线程（它们驱动同一线程上的 FIFO job 队列）；
  CPU/阻塞 `std.sync` 调用仍阻塞整个执行器线程；没有并行、M:N、跨平台或 Send/Sync
  检查。TaskGroup/cancel 是单线程协作式 API，不提供跨线程 `Send`/`Sync` 契约。

## 6. 已落地范围与诚实 gap（2026-12-26）

- **已实现**：`async def`/`await`/`Future[T]`/`Promise[T]`；`then`/`map`/`flat_map`/
  `recover`；`Error` + `error_kind`/`error_line`/`error_message`；`fail`；`block_on`；
  `cancel(p)`；`TaskGroup` + `group_new`/`group_adopt`/`group_cancel`/`group_wait`；
  `async def main` 根入口；lambda/闭包/具名 def/函数类型参数回调；多观察者共享
  Promise；handler 始终由 FIFO 队列入队执行（即使源已结算）。`async_await`、
  `async_block_on`、`async_closure`、`async_cancel`、`async_group` 为
  compiled+interpreted parity 用例；`async_mut_param`、`async_callback_type`、
  `async_block_on_in_task`、`await_outside_async`、`group_wait_outside_async`、
  `async_cancel_not_future` 为 checker/parser 拒绝例。
- **取消/结构化范围**：queued 取消立即拒绝并跳过 body；running 取消在下一 await/
  group_wait/结束点协作中止并递归级联子任务和自有 group；首错自动取消 group 兄弟并
  在 group_wait/父任务完成处传播；父任务正常完成前等待全部自有 group，失败/取消路径
  也先清理等待；cancelled Error kind=1 可经 recover/then on_err 观察，与 fail kind=0
  区分；同步辅助函数参数/回调捕获可持有 TaskGroup/Future 句柄。这些都在两后端同输出。
- **类型范围**：T/U 支持具体标量、`str`、`struct`、`enum` 和 `None` 载荷；嵌套
  `Future[Future[T]]`、把数组/函数类型作为异步载荷、`Array[Future[T], N]` 由
  checker 拒绝或记录为 gap。TaskGroup 是具体不透明句柄，不是 async def 参数/结果载荷。
  函数类型的回调签名比较、`Future` 赋值/返回兼容性和 `block_on`/`fail`/`group_wait`
  的位置检查由 `checker.vel` 末尾的 typed async pass 完成，并把推导出的 packed 结果
  写入调用节点 `NT_TY` 供两个后端读取。
- **错误/资源处理**：普通失败保留消息与行号，取消用独立 kind=1；`block_on` 根拒绝
  打印诊断并以状态 2 结束；解释器经 `afail` 显式传播（与 `?` 的 `unwind` 分开），
  编译路径经 runtime `longjmp` 到当前任务 job frame，二者都在结构化完成后让任务
  Promise reject/fulfill 而不是刺杀进程。
- **未实现/后续 gap（不声称完成）**：async 方法（checker 明确拒绝）；`async lambda`
  （无语法）；并行/M:N/跨线程 Send-Sync；`Array[Future[T], N]` / `Future[Future[T]]`；
  结构化取消的超时/截止时间、取消原因枚举、任务本地 `is_cancelled()` 查询、可恢复的
  group 返回值流（当前 group 只传播首个 failure/cancelled，子结果由各自 Future 读取）；
  阻塞 `std.sync` 调用中的取消检查点；C runtime 记录回收/GC；解释器固定表扩容；
  self-host runtime。取消级联与 TaskGroup 的契约以第 3 节为准，均已在两执行器实现。
