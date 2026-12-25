# 便利语法：链式比较、条件表达式、for-in

状态：已在自举编译器中端到端实现（解析器、解析改名、检查器、解释器、LLVM）。
解释器与本地编译产物共用同一份 golden 输出；每节末尾列出对应测试用例。
这里的 `for ... in` 只针对数组与 `str` 的语法，还不是泛型迭代器协议。

## 链式比较

`a < b < c` 的含义是 `a < b and b < c`，求值规则与 Python 一致：

- 每个操作数至多求值一次，从左到右；中间操作数是链两侧共用的同一个值，
  不会重复求值；
- 短路：`a < b` 为假时不再对 `c` 求值；
- 每一对相邻操作数都用与对应二元比较完全相同的规则检查，包括整数字面量
  适配（`b: u8` 时 `0 < b < 10`）；
- 结果是 `bool`。

六个比较运算符可以任意组合成链。`str` 与 `bool` 只支持 `==` / `!=`，
因此它们的链也只能用这两个。`not`、`and`、`or` 的优先级不变：
`a < b < c and d` 是 `(a < b < c) and d`。单个比较保持原有的 AST 形状与
行为；链是单独的节点，所以 `1 < 2` 与 `1 < 2 < 3` 都可用。

测试：`chained_compare`（`run`）、`sugar_syntax`（`dumps`）。

## 条件表达式

`a if cond else b` 先求值 `cond`（必须是 `bool`，与 `if` 语句的条件规则
相同），然后只求值并产生其中一个分支。未选中的分支不会被求值。优先级
与 Python 相同：低于 `or`，右结合；所以 `1 + 2 if c else 3 + 4` 是
`(1 + 2) if c else (3 + 4)`，而 `a if c else b if d else e` 向右嵌套。

两个分支必须是同一类型——完整类型，包括是哪一个 struct/enum 以及数组
长度。这里不做数值宽度间的隐式合并：`1 if c else 2.0` 是类型错误，需要
显式把两边写成同一类型。

测试：`conditional_expr`（`run`）。

## for ... in

```
for x in xs { ... }     # xs: Array[T, N]    -> x: T
for ch in s { ... }     # s: str            -> ch: str
```

- 可迭代对象在第一次迭代前只求值一次。
- 数组按索引顺序走 `0 .. N-1`；`x` 的类型是元素类型：`int`、`i32`、`u8`、
  `float`（`f32` 元素以 `float` 到达）、`bool`、`str`、struct 本身或
  enum 本身。
- `str` 产生单字节 `str` 值，与 `s[i]` 完全一致。
- 循环变量是循环自身作用域内的只读绑定；像普通块局部变量一样可以遮蔽
  外层名字，不需要写类型标注。struct/enum 元素会被复制进循环变量（值，
  不是数组的视图）。
- `break`、`continue` 与 range 循环一致；嵌套循环以及对参数数组的循环
  都可用。
- `for i in range(...)` 行为不变。

测试：`for_in_array`、`for_in_string`、`module_sugar`（`run`）、
`for_in_type_error`（`refuse`）。

当前还不是什么：`for ... in` 背后没有迭代器 trait 或泛型 `Iterator` 协议，
只定义了 `str` 与 `Array[T, N]` 两种可迭代对象；循环变量类型由可迭代
对象的类型静态推出。循环头不支持元组解构，没有 `for ... else`，没有生成器。

## 已知缺口与限制

- LLVM 后端只在可迭代对象是局部变量（或参数）名字时降级 `for x in arr`：
  数组在该后端不是一等值，因此 `for x in make_array()` 或
  `for x in holder.field` 会被后端拒绝；解释器能处理这些形状。`str` 的
  可迭代表达式则可以是后端本来就能构造为 `str` 的任意表达式。
- 分支类型为 `Array[...]` 的条件表达式会被检查器拒绝：Vela 0.1 中数组值
  只能通过有名字的绑定访问。
- 由于 `Array[T, 0]` 声明目前不被 LLVM 后端编译（既有上限，与 for-in
  无关），零元素数组上的 `for ... in` 在 LLVM 路径上不可达。
- 条件表达式的 `None` 分支仍受 LLVM 后端既有“`None` 不是值”的限制。

## 实现位置

- 解析器：链式比较是 53 号节点加 54 号链接节点（`parse_cmp`）；条件表达式
  是 52 号节点（`parse_expr`）；`for x in it` 是 55 号节点（`parse_for`）。
  单个比较仍是 30 号节点。
- 解析改名：遍历新节点；foreach 由 `iter_elem_packed` 从可迭代对象算出
  循环变量的 packed 元素类型，写入 foreach 节点的 NT_LIT（帧槽位写入
  NT_SLOT）。
- 检查器：每个链接都用与二元比较相同的 `ck_compare_pair` 检查；条件
  表达式的条件必须是 `bool`，两臂必须有相同 packed 类型；foreach 变量以
  其元素类型压入作用域。
- 解释器：链用“上一个格子成为下一个左操作数”的方式求值；条件表达式先
  求条件再求一个分支；`exec_foreach` 用 `elem_load` 与值拷贝遍历
  str/数组。
- LLVM：`ll_cmp_vals` 由单个比较与链的每个链接共用；`ll_cmp_chain` 让每个
  中间操作数成为一个 SSA 值，链接为假时直接跳到唯一出口；`ll_ifexpr` 把
  选中分支存入入口块里的结果槽；`ll_foreach` 降级为带入口块索引槽的索引
  循环，并按元素类型（含 str、struct、enum、f32）加载。
- 转储：新节点打印为 `ifexpr`、`cmpchain`、`foreach`。
