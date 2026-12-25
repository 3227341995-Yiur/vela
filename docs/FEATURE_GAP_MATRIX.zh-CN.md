# Vela 特性缺口矩阵（持续更新）

状态基线：`team/async` 集成 `main 10a0ddb` + async 实现，构建成功，LLVM IR
fixpoint 43,341,363 bytes identical；完整测试 423 passed / 0 failed（423 checks，
799 captures）。本表按 Python 语言参考/PEP（async/await、数据模型、迭代/生成器、
模式匹配、typing 与错误传播）、Rust Reference/async book（泛型、traits、
所有权/借用、Future）、Go/C 标准等权威规范的语义要求审计当前代码；
**不是功能已完成声明**。

状态：`集成验证` 已合并并跑过完整套件；`进行中` 有独立 worktree/owner；
`部分` 只完成切片；`未分配` 无人负责，是下一轮必须补齐的大项。

| 领域 | 必须达到的能力 | 当前状态与证据 | owner/task | 明确缺口 / 下一步 |
|---|---|---|---|---|
| 模块系统 | 文件=模块、默认私有、显式 pub、import/from、类型/函数/成员/枚举可见性 | 集成验证，`aa10683`；模块过滤与完整套件覆盖可见性正负例 | — | 模块级重新导出/签名文件；逻辑模块身份不再依赖内部 `$file` 链接名 |
| 并发同步原语 | 真实 mutex/condvar/有界多生产多消费通道、正确唤醒/关闭 | 集成验证，`3001a3b` + `ccfe2d1`；原生线程/通道测试 | task-6 completed | 无静态 Send/Sync、句柄可复制、消息只有 64 位 word、无超时/取消/select/poisoning；Windows-only |
| stdlib 字节/编码 | 可增长缓冲、严格 UTF-8/BOM、公开/私有 API 收口 | 集成验证，`08c212c` + `7146379` | task-7 completed | Buffer 是具体 u8 缓冲且仅编译路径；非泛型集合；无流式转码、Unicode 规范化、固定 64 槽 split/join 仍在 |
| runtime 自托管 | 语言语义/runtime 从 C 迁到 Vela/LLVM 生成码，C 只剩 OS ABI | 部分：`b1bd3e6`/`6697b62`/`037aa10` 删除 intern；`cfbc4ed` 删整/布尔输出；`d24e6aa`/`4b02f09` 再删 stdout/stderr/float 输出 6 个导出，`vela_llvm_*` 18→12；task-17 切片（2026-12-26）删除 1,932,946 字节/29,851 行生成 C 编译器 `compiler/bootstrap/vela.c` 与 old-emitter→C 引导依赖，改为 LLVM 构建的原生编译器种子 `vela-seed.exe.gz`（2,108,746 字节）解压引导；去 C 导出仍 12+29 个 | task-17 in_progress（不等于完成） | 仍剩 12 个 `vela_llvm_*` + 29 个 raw `vela_*` 导出；`vela_runtime.h` static 语义 helper 与 `vela_llvm_shim.c/.h` 仍在；种子仍是预编译二进制（非最小 seed）；PowerShell/LLVM/MSVC 工具链仍在；**不是完整自举** |
| Lambda/闭包/函数式 | 一等函数、lambda、词法捕获、闭包作为参数/返回值/局部值 | 集成验证，`a157fa8`/`2e421a2`；lambda 正例与捕获正负例 | task-1 completed | 不可变按值捕获，无可变引用捕获、递归 lambda、async lambda；闭包环境无 GC |
| Python 语法糖 | 链式比较（中间操作数一次求值）、条件表达式、for-in、更多复合语法 | 集成验证：`5a15abb`/`7bf1d0f` 提供链式比较（52/53/54）与条件表达式；for-in 由迭代器协议负责 | task-2 completed | 数组值条件表达式尚被检查器拒绝；默认/关键字/可变参数、解包、更多推导式未分配 |
| 泛型/约束/traits | 真类型参数、约束/trait、静态实例化、泛型函数/类型/容器 | 集成验证，`98d7e52`/`6c25fd6`；泛型过滤 26/26，完整 419/419；节点 57 tparam/58 bound/59 targ/60 trait/61 impl（56 留给 for-in） | task-10 completed | 仅显式类型实参；无泛型 enum/method、trait objects/dyn、默认方法、supertrait、关联类型、泛型 impl/特化、const generics；单态化代码膨胀；`std.collections` Box/Pair 是值容器不是可增长集合 |
| Result/Option/?/空值 | Result/Option 载荷、`?` 提前返回、非空类型、错误传播 | 集成验证，`ce38dd4`/`224bf47`；Option/Result 正例、嵌套 enum、拒绝例 | task-3 completed | 非空类型仍是 Option 概念，无真正 non-null 引用类型；`?` 无 From 转换、禁用于带 defer/errdefer 的函数；泛型 enum 尚缺；无 stdlib 组合子 |
| 模式匹配 | 嵌套解构、or-pattern、guard、enum 穷尽/可达性诊断 | 集成验证，`c797b5e`/`5a79392`；嵌套 enum、or、guard、穷尽性测试 | task-4 completed | 无 struct 解构、字面量模式、嵌套 or、限定变体受限；无绑定 `@`、切片模式 |
| 所有权/可变性/生命周期 | move/复制、借用冲突、mutability、生命周期/值语义 | 集成验证，`e4d8e33`/`84e0e00`；`5fa1d06` 把所有权遍历补到 `?`/条件/链式比较；参数移出、数组重新初始化正负例 | task-5 completed | 无引用类型 `&T/&mut T`、生命周期/返回引用、Drop、部分移动；`mut` 不是独占借用（可经非 mut 实参/形参下传），本切片不是内存安全证明；数组不能从函数返回/做 struct 字段；Buffer 等裸句柄仍靠约定 |
| Async/await/Future | `async def` 返回类型化 Future、`await` 类型传播、执行器/调度、错误/取消/超时/结构化并发 | 集成验证（`team/async` 集成分支：合并 main `10a0ddb` + async 实现，见 `ASYNC_MODEL.zh-CN.md`）：typed `Future[T]`/`Promise[T]`/`Error` + `fail`、`async def`/`await`、`then`/`map`/`flat_map`/`recover`、`block_on`、`async def main`、lambda/闭包/具名 def 回调（含 closure-capture parity）、单线程 FIFO 解释器 + C runtime/LLVM runner+trampoline | lambda-dev / task-9 completed | 单线程协作式第一版，不是并行 M:N/Send-Sync；`TaskGroup`/取消级联、async 方法、async lambda、`Array[Future[T],N]` 是后续 gap；旧 worker-pool 原型不得再当完成 |
| 迭代器/生成器/推导式 | 可复用迭代器协议、for-in 消费迭代器、惰性 yield/生成器、推导式 | 集成验证，`f3466f7`/`c97dc3f`：结构协议 + `for x in expr`（数组/`str`/struct 迭代器/`iter()`）+ `std.iter`，节点 56；正负例 | task-11 completed | 无 `yield` 协程、推导式、`with`、泛型适配器；自定义 `next()`/`iter()` 协议未在泛型体内系统测试；字符串迭代仍是字节 |
| FFI 安全边界 | 能力化/显式 unsafe 边界、类型/ABI 校验、C 依赖最小化 | 部分/未分配 | task-13 pending | `extern c` 仍较裸；无 capability 模型、结构体/字符串函数边界限制；需补审计与实现 |
| 异常/错误模型与诊断 | 通用错误模型、来源/链、错误信息位置/恢复 | 部分：Option/Result + `?`；异步分支已合并 typed `Error`/`fail`（`recover`/`then` 的 on_err 可读 kind/line/message） | task-3/9 部分 | 无统一错误来源/链；stdlib 仍大量 bool/空串失败；panic 与 Result 未统一 |
| 标准库成熟度 | 泛型集合、IO/Reader/Writer、格式化、网络/DNS/TLS、时间、路径、解析/序列化、并发 | 部分：字节/编码/同步/迭代器等切片；泛型 Box/Pair/Order 值容器 | task-7/10/11 后无全面 owner | 泛型可增长容器/哈希/IO/JSON/HTTP/TLS/时区/日志/测试框架/随机/哈希/压缩等大量缺口（见 STD_AUDIT） |
| 顶层语法补全 | 装饰器/上下文管理器、格式化说明符、异常处理糖、模块化包/重新导出等 Python 风格便利 | 未分配 | task-15 pending | 需以 Python 参考逐项建 conformance；不得只做关键字 |
| 内存安全/所有权后运行时 | 安全分配对象生命周期、越界/释放检查、并发安全、无泄漏 | 部分：ownership 前端规则 + O2 后 14 个安全/边界测试（`team/perf`）；仍有裸 `mem`/Buffer 别名 | ownership task-5 + perf task-16 completed | 当前 `mem`/Buffer 裸地址可别名；解释器路径缺 Buffer；ownership 不覆盖全部借用/生命周期；需与 runtime、Send/Sync 协同 |

## 当前并行队伍与已完成合并

- **已完成并合并**：task-1 lambda（`a157fa8`）、task-2 sugar（`5a15abb`/`7bf1d0f`）、
  task-3 types（`ce38dd4`/`224bf47`）、task-4 patterns（`c797b5e`/`5a79392`）、
  task-5 ownership（`e4d8e33`/`84e0e00` + `5fa1d06`）、task-6 concurrency
  （`3001a3b`/`ccfe2d1`）、task-7 stdlib（`08c212c`/`7146379`）、task-8 runtime
  切片（`b1bd3e6`/`6697b62`）、task-9 async（`team/async` 集成分支，合并
  main `10a0ddb`；typed Promise/await/block_on + closure parity）、task-10 generics
  （`98d7e52`/`6c25fd6`）、task-11 iterators（`c97dc3f`/`f3466f7`）、task-16 perf
  （`113b06d`/`55e3f3a`）。
- **进行中**：task-17 完整自举收口（runtime-dev；12 个 `vela_llvm_*` + 29 个 raw `vela_*`
  仍待迁）。
- **待认领**：task-13 FFI 安全边界、task-14 字符串/格式化/IO、
  task-15 内建清理/错误诊断统一/语法补全 backlog。

## 从既有审计补记、尚未开始的 backlog（不冒充在开发）

- **task-13**（pending）：FFI 安全边界与跨平台 OS/ABI 抽象；独立 unsafe/能力边界、
  类型化句柄/生命周期/资源契约，不再让 `extern c` 与 shell 泄漏成普通 API。
- **task-14**（pending）：字符串/格式化/IO 完整层：owned UTF-8 `String` 与 bytes、
  f-string 的 `Display`/格式说明符、builder/rope、泛型 `Reader`/`Writer` 与 Result
  错误；替换现有固定槽 split/join 和仅编译 Buffer。
- **task-15**（pending）：内建函数表清理/错误与诊断统一/语法补全 backlog：
  内建迁到类型化 stdlib，`defer`/`errdefer` 围绕 Result 重整，并补齐
  default/keyword/varargs/splat、推导式/装饰器/上下文管理器、字面量/运算符/切片
  表面和 typed parallel-for/结构化迭代。
- **task-17**（in_progress，不等于完成）：移除其余 C runtime 语义 helper、
  bootstrap 种子与 PowerShell/LLVM 工具链依赖。2026-12-26 切片已移除
  1.93MB 生成 C 编译器 seed 与 old-emitter→C 引导路径（改为 LLVM 构建的原生
  种子 `vela-seed.exe.gz` 解压引导，见 RUNTIME_SELFHOST）；仍剩 12+29 个 C
  导出、C runtime/shim 语义、预编译种子最小化与 PowerShell/LLVM/MSVC 工具链。
  async 切片新增 13 个 Promise executor C 导出，并保留头文件中无调用者的旧
  future/args/dispatch 静态 helper，属于诚实记录中的后续清理债务。

当前 agent slot 已不再被早期 8 个任务占满；按依赖与明确验收顺序继续认领，
不因用户举例才补。

## 验收规则

1. 每项必须有正面与负例 conformance、边界/资源测试，并在解释器与 LLVM 路径一致；
2. 独立 worktree 提交 -> lead 审阅/合并 -> 主树重建（link-compiler、
   tools/build.ps1；种子用 -RegenerateSeed 重生成）-> 完整套件全绿；
3. 任何 parser-only、单一后端、固定槽、只能特定类型/特定数量工作的实现都退回；
4. 合并时同步解决文档/manifest/生成代码冲突，并提交最终 bootstrap 种子；
5. async/await 对外先讲清 `async def` / `await` / `block_on` 三件事，Promise
   链式组合子（map/flat_map/then/recover）是可选项，不作为理解门槛。
