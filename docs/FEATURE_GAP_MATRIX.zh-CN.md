# Vela 特性缺口矩阵（持续更新）

状态基线：集成后的 main 构建成功，LLVM IR fixpoint 51,966,683 bytes identical；
完整测试 312 passed / 0 failed（312 checks，580 captures）。本表按 Python 语言
参考/PEP（async/await、数据模型、迭代/生成器、模式匹配、typing 与错误传播）、
Rust Reference/async book（泛型、traits、所有权/借用、Future）、Go/C 标准等
权威规范的语义要求审计当前代码；**不是功能已完成声明**。

状态：`集成验证` 已合并并跑过完整套件；`进行中` 有独立 worktree/owner；
`部分` 只完成切片；`未分配` 无人负责，是下一轮必须补齐的大项。

| 领域 | 必须达到的能力 | 当前状态与证据 | owner/task | 明确缺口 / 下一步 |
|---|---|---|---|---|
| 模块系统 | 文件=模块、默认私有、显式 pub、import/from、类型/函数/成员/枚举可见性 | 集成验证，`aa10683`；模块过滤 26/26，完整套件 312/312 | — | 模块级重新导出/签名文件；逻辑模块身份不再依赖内部 `$file` 链接名 |
| 并发同步原语 | 真实 mutex/condvar/有界多生产多消费通道、正确唤醒/关闭 | 集成验证，`3001a3b` + `ccfe2d1`；3 个原生线程测试 | task-6 completed | 无静态 Send/Sync、句柄可复制、消息只有 64 位 word、无超时/取消/select/poisoning；Windows-only |
| stdlib 字节/编码 | 可增长缓冲、严格 UTF-8/BOM、公开/私有 API 收口 | 集成验证，`08c212c` + `7146379` | task-7 completed | Buffer 是具体 u8 缓冲且仅编译路径；非泛型集合；无流式转码、Unicode 规范化、固定 64 槽 split/join 仍在 |
| runtime 自托管 | 语言语义/runtime 从 C 迁到 Vela/LLVM 生成码，C 只剩 OS ABI | 部分：`b1bd3e6`/`6697b62`/`037aa10` 删除 `vela_llvm_intern/interned` C 导出 | task-8 completed | 仍剩 arena/宿主 IO/参数/打印/emit/warn 等 C 导出；bootstrap C 仍走 static intern；不是全自举 |
| Lambda/闭包/函数式 | 一等函数、lambda、词法捕获、闭包作为参数/返回值/局部值 | 进行中（从 `aa10683` 起的独立 worktree） | lambda-dev / task-1 | 尚未交付/合并；检查捕获规则、解释器/LLVM 一致 |
| Python 语法糖 | 链式比较（中间操作数一次求值）、条件表达式、for-in、更多复合语法 | 进行中 | sugar-dev / task-2 | 待交付；默认/关键字/可变参数、解包、更多推导式未分配 |
| 泛型/约束/traits | 真类型参数、约束/trait、静态实例化、泛型函数/类型/容器 | 进行中 | generics-dev / task-10；type-dev 也涉及类型语义 | 尚未交付/合并；不得用固定槽或单类型复制冒充泛型；运算符重载/更多约束待检 |
| Result/Option/?/空值 | Result/Option 载荷、`?` 提前返回、非空类型、错误传播 | 进行中 | type-dev / task-3 | 尚未交付/合并；需与泛型整合；禁止固定 int/str 假 Result |
| 模式匹配 | 嵌套解构、or-pattern、guard、enum 穷尽/可达性诊断 | 进行中 | patterns-dev / task-4 | 现有只支持单层绑定；完整匹配待交付；与枚举限定/可见性整合 |
| 所有权/可变性/生命周期 | move/复制、借用冲突、mutability、生命周期/值语义 | 进行中 | ownership-dev / task-5 | 尚未交付/合并；Buffer 等现有代码仍靠文档约定单所有者；分布式检查需统一解释器/LLVM |
| Async/await/Future | `async def` 返回类型化 Future、`await` 类型传播、执行器/调度、错误/取消/超时/结构化并发 | 原状是受限 int/None token 实验；现在进行中 | async-dev / task-9 | 当前不能 await 任意类型化 Future；不得只做 parser 关键字；需要运行时/线程整合/测试 |
| 迭代器/生成器/推导式 | 可复用迭代器协议、for-in 消费迭代器、惰性 yield/生成器、推导式 | 切片已提交待合并：`team/iterators`（合并当前 main）的结构协议 + `for x in expr`（数组/`str`/struct 迭代器/`iter()`）+ `std.iter`，见 `ITERATORS.zh-CN.md` | iterator-dev / task-11 | 无 `yield` 协程、推导式、`with`、泛型适配器；`for x in expr` 用节点 kind 56（46-50 归 patterns/lambda，52-55 归 sugar）；sugar 不再重复数组/`str` for-in |
| FFI 安全边界 | 能力化/显式 unsafe 边界、类型/ABI 校验、C 依赖最小化 | 部分/未分配 | 无专用 task | `extern c` 仍较裸；无 capability 模型、结构体/字符串函数边界限制；需补审计与实现 |
| 异常/错误模型与诊断 | 通用错误模型、来源/链、错误信息位置/恢复 | 部分（各域枚举+Result 方向） | type-dev 部分 | 统一 Result/Option 后仍缺错误来源/链；stdlib 仍大量 bool/空串失败 |
| 标准库成熟度 | 泛型集合、IO/Reader/Writer、格式化、网络/DNS/TLS、时间、路径、解析/序列化、并发 | 部分：只完成字节/编码/同步等切片 | task-7 completed 后无全面 owner | 泛型容器依赖 generics；IO/JSON/HTTP/TLS/时区/日志/测试框架/随机/哈希/压缩等大量缺口（见 STD_AUDIT） |
| 顶层语法补全 | 装饰器/上下文管理器、格式化说明符、异常处理糖、模块化包/重新导出等 Python 风格便利 | 未分配 | 无专用 task | 需以 Python 参考逐项建 conformance；不得只做关键字 |
| 内存安全/所有权后运行时 | 安全分配对象生命周期、越界/释放检查、并发安全、无泄漏 | 部分（mem 暴露裸内存） | ownership-dev 部分 | 当前 `mem`/Buffer 裸地址可别名；解释器路径缺 Buffer；需所有权规则与 runtime 协同 |

## 当前并行队伍（从最新 green `037aa10` 起的独立 worktree）

- 进行中：lambda-dev/task-1、sugar-dev/task-2、type-dev/task-3、patterns-dev/task-4、
  ownership-dev/task-5、async-dev/task-9、generics-dev/task-10、iterator-dev/task-11。
- 已完成并合并：task-6 concurrency、task-7 stdlib、task-8 runtime（均为切片，不是全领域完成）。
- 尚无人负责的大项：FFI 安全边界、默认/关键字/可变参数与解包、上下文管理器/
  装饰器/格式化说明符、std 泛型容器与 IO/JSON/HTTP/TLS/时区等。

## 从既有审计补记、尚未分配的 backlog（不冒充在开发）

- **task-12**（pending）：真正自举收口；清掉剩余 C runtime/bootstrap/toolchain
  依赖（当前仍有 `compiler/bootstrap/vela.c`、`runtime/*.c/.h`、PowerShell 脚本与
  LLVM/Clang/MSVC 构建依赖）。
- **task-13**（pending）：FFI 安全边界与跨平台 OS/ABI 抽象；独立 unsafe/能力边界、
  类型化句柄/生命周期/资源契约，不再让 `extern c` 与 shell 泄漏成普通 API。
- **task-14**（pending）：字符串/格式化/IO 完整层：owned UTF-8 `String` 与 bytes、
  f-string 的 `Display`/格式说明符、builder/rope、泛型 `Reader`/`Writer` 与 Result
  错误；替换现有固定槽 split/join 和仅编译 Buffer。
- **task-15**（pending）：内建函数表清理/错误与诊断统一/语法补全 backlog：
  38 个内建迁到类型化 stdlib，`defer`/`errdefer` 围绕 Result 重整，并补齐
  default/keyword/varargs/splat、推导式/装饰器/上下文管理器、字面量/运算符/切片
  表面和 typed parallel-for/结构化迭代。

这些来自 `docs/LANGUAGE_AUDIT.zh-CN.md`、`docs/REDESIGN.zh-CN.md`、
`docs/ROADMAP*`、`docs/STD_AUDIT.zh-CN.md` 的既有审计与代码核对；当前 8 个
agent slot 已被 task-1/2/3/4/5/9/10/11 占满，待有空位或完成合并后按依赖顺序
assign，不因用户举例才补。

## 验收规则

1. 每项必须有正面与负例 conformance、边界/资源测试，并在解释器与 LLVM 路径一致；
2. 独立 worktree 提交 -> lead 审阅/合并 -> 主树重建（link-compiler、
   old-emitter、tools/build.ps1）-> 完整套件全绿；
3. 任何 parser-only、单一后端、固定槽、只能特定类型/特定数量工作的实现都退回；
4. 合并时同步解决文档/manifest/生成代码冲突，并提交最终 bootstrap 种子。
