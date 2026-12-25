# Vela 模块语义

本文描述 Vela 模块系统当前的设计规则。文件是模块；成员默认私有；`pub`
显式导出。模块的身份与其逻辑声明绑定，源码路径只用于诊断定位。

## 1. 文件与声明

- 一个 `.vel` 文件是一个模块。
- 一个程序只有一个根模块，根模块中的 `main` 是程序入口。
- 顶层声明只有三类可以导出：`def`、`struct`、`enum`。
- 其他模块不能通过裸名访问本模块的顶层声明；必须先 `import` 并建立
  `from` 绑定或模块别名。

```vela
pub def open(x: int) -> int {
    return helper(x)
}

def helper(x: int) -> int {       # 私有：只有本模块能调用
    return x + 1
}
```

`pub` 只允许出现在：

- 顶层 `def`、`struct`、`enum` 前；
- `struct` 体直接一层的 `pub def` 方法前；
- `struct` 体直接一层的 `pub name: Type` 字段前。

方法体内部的绑定不能写 `pub`。`pub` 不能修饰 enum variant；variant 的可见性
始终继承所属 enum。

## 2. 导入

```vela
import geometry as g               # 模块别名
from geometry import area          # 单一名字绑定
from geometry import area as a, origin
```

- `import M as x` 只为 `x` 建立一个模块别名；不会把 `M` 的成员平铺到当前模块。
- `from M import name [as local]` 把该名字绑定到当前模块，并可用 `local` 访问。
- 没有从其他模块裸用函数、类型或 enum variant 的路径。
- 导入的函数、类型、enum variant 都会检查源模块声明的 `pub` 位。
- 私有名字不会因为导入而“漏进来”：错误会明确说明是 private 类型、函数或
  variant。

模块别名可用于：

- 调用公开函数：`g.area(r)`；
- 构造公开 struct：`g.Point(x, y)`；
- 在类型位置写公开类型：`p: g.Point`；
- 写公开 enum 的 variant 表达式：`g.Red(...)`；
- 在 match pattern 中写限定 variant：`g.Red(value)` / `g.Red`；
- 从公开 struct 读取公开字段、调用公开方法。

## 3. 可见性

默认私有适用于：

- 顶层 `def`、`struct`、`enum`；
- `struct` 字段和方法；
- enum 的全部 variant。

显式规则：

1. 顶层 `pub def` / `pub struct` / `pub enum` 才可跨模块导出。
2. 一个公开 struct 的字段和方法仍各自受 `pub` 控制；未标注的字段/方法只有
   声明模块能读写或调用。
3. 私有 struct 的成员即便带 `pub`，其类型本身仍不能从其他模块命名；实际上
   只能由声明模块使用。
4. 一个 struct 至少有一个非 `pub` 字段时，其他模块不能直接调用
   `Struct(args...)` 构造它；构造必须在本模块内通过工厂/公开方法完成。
5. enum 的公开性决定其全部 variant 的公开性；私有 enum 的 variant 不能被
   其他模块通过 `import`、`from` 或模块别名使用。

这些规则适用于字段读、字段写、方法调用、类型注解、构造调用和 match pattern；
名字在模块边界不会自动展开成全局符号。

## 4. 命名空间与内部名字

模块加载器为函数、struct、enum、enum variant 建立模块限定的内部名字，并同步
改写本模块内的引用与模式。`from M import name` 和 `alias.name` 解析到目标
模块的声明后才参与名称解析；未定义或未导出的名字不会静默回退成同名全局名。

编译器的诊断路径仍保留真实文件与行号；模块身份自身不依赖某个操作系统的
绝对路径拼写。

## 5. 当前边界

以下规则是有意写明的限制，不应被误当成已解决的特性：

- 一个模块内 enum variant 仍按拼写唯一；两个 enum 在同一模块声明同名 variant
  会被拒绝。同名词消歧（如 `Color.Red` 与 `Shape.Red`）属于后续类型导向
  解析阶段。
- match pattern 支持嵌套 enum payload、顶层 or 模式与 guard；限定 variant
  名字在嵌套位置同样可用。仍不支持 `Color.Red` 这种按类型消歧（一个模块内
  variant 拼写仍须唯一），也不支持 struct 结构模式与字面量模式（见
  PATTERN_MATCHING.zh-CN.md）。
- `pub` 没有字段/方法的独立默认继承规则；公开 struct 的成员要逐个明确导出。
- 模块接口没有单独的 `module` 文件/签名文件；`pub` 声明直接写在实现文件中。

## 6. 示例

```vela
# shapes.vela
pub struct Point {
    pub x: int
    pub y: int
    pub def sum(self: Point, scale: int) -> int {
        return (self.x + self.y) * scale
    }
}

struct Hidden {
    n: int
}

pub enum Mode {
    Fast
    Slow(value: int)
}
```

```vela
import shapes as s

def main() -> None {
    p: s.Point = s.Point(2, 3)
    print(p.sum(2))
    match s.Slow(7) {
        s.Fast { print(0) }
        s.Slow(v) { print(v) }
    }
}
```

工作名 `name$<file>` 只是编译器内部的链接键；语言可见的语义是“模块拥有该
声明”，不是文件路径成为名字。
