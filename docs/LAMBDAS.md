# Lambdas and closures

Vela has first-class lambda expressions. A lambda is a function value with the
same explicit parameter and result annotations a `def` carries, plus lexical
capture of the enclosing function's bindings.

## Syntax

```vela
lambda(x: int) -> int: x * 2          # expression body
lambda(x: int) -> int {               # block body
    y: int = x * 3
    return y + 1
}
lambda(a: int, b: int) -> int: a + b  # several parameters
lambda() -> int: 42                   # no parameters
```

The `lambda` keyword separates a lambda from a parenthesised expression and
from a function type `(int) -> int`, and the `: expr` / `{ ... }` body keeps the
intent readable when lambdas are nested (`lambda(a: int) -> (int) -> int:
lambda(b: int) -> int: a + b`).  Typing is explicit, like every other
definition in Vela: parameter annotations are required (`lambda(x) -> ...` is
refused with `lambda parameter 'x' has no type annotation`) and the result type
is always written after `->`.  There is no lambda type inference.  The body is
either one expression after `:` or a block; `lambda(x: int) -> int { ... }` and
`lambda(x: int) -> int: { ... }` both denote a block body.  A block body with a
non-`None` result must return on every path (the same rule a `def` has), and
its `return` statements use the ordinary return rules.

The type of a lambda is the ordinary function type `(T1, ..., Tn) -> R`; the
parser allocates that signature in the type pool.  A lambda is therefore a
value where any function-typed value is expected:

```vela
def apply(f: (int) -> int, x: int) -> int {
    return f(x)
}

def make_adder(n: int) -> (int) -> int {
    return lambda(x: int) -> int: x + n
}

def main() -> None {
    double: (int) -> int = lambda(x: int) -> int: x * 2
    print(apply(double, 21))
    add10: (int) -> int = make_adder(10)
    print(add10(5))
}
```

## Capture semantics: by value

Capture is **lexical and by value**.  Creating a closure snapshots every
binding of the enclosing function (or enclosing lambda) that its body refers
to:

* scalars (`int`, `float`, `bool`, `u8`, `i32`), function values and `str`
  headers are copied;
* `struct` and `enum` values are copied into storage the closure owns, so a
  later field write through the original binding is not visible through the
  closure (`make_reader` in `tests/cases/core/lambda_capture.vel` pins this);
* arrays and function values retain their ordinary value semantics: an array
  is a handle to its elements (capturing it keeps that handle, not a deep
  copy), and a captured closure is the same closure.  Under the ownership
  slice ([OWNERSHIP.zh-CN.md](OWNERSHIP.zh-CN.md)) an array is the non-Copy
  owning handle, so capturing an array **moves** it: the closure takes the
  handle and the enclosing binding is dead afterwards (a later use is a
  `use of moved value` safety error).

Captured bindings are **read-only inside the lambda** (the checker pushes them
as non-`mut` locals), and a `mut` binding of the enclosing function is *not* a
mutable capture: the closure keeps the value it had when it was created.
There is deliberately no mutable-reference capture in this slice; the
ownership/mutability rules -- including the move of a non-Copy capture and the
checking of a lambda body as its own function -- are in
[OWNERSHIP.zh-CN.md](OWNERSHIP.zh-CN.md).

A lambda nested inside another lambda may refer to a binding of any enclosing
frame.  The resolver propagates the capture through every intermediate lambda
(`ensure_lambda_binding`): the outer lambda gains a hidden slot filled from its
environment, and creating the inner closure reads that slot.  This is ordinary
closure conversion, not a fixed set of capture slots; a lambda can capture any
number of bindings, bounded only by the compiler's arena/table limits.

The resolver records each capture as a capture record in the node-free tail of
the memory arena: source slot in the creating frame, hidden local slot in the
lambda's frame, and both packed kinds.  Each lambda owns a function record
(`FT_CAP` links its capture chain; `FT_OWNER == -2` marks a lambda) and its
body is walked in the enclosing scope, so names are resolved exactly once and
a reference to an outer binding becomes an ordinary local reference to the
hidden capture slot.

## Runtime representation

**Interpreter.** A function value is a `K_FN` cell: `A` is the function-table
index, `B` the heap cell where its environment starts and `C` the number of
environment cells.  `eval_lambda` copies each captured value by value into the
environment; `enter_call` fills the lambda's hidden local slots from the
environment before running the body.  Closure environments are kept alive past
the creating frame by a persistent heap floor (`vm.hkeep`).  The interpreter
does not reclaim those cells: the floor moves up when a closure is made and
never down, so a program that creates closures in an unbounded loop can hit
the interpreter's heap ceiling.  This is an arena without a collector, not a
leak in a program with a bounded number of closures.

**LLVM backend.** A function value is a pointer to a 24-byte closure record of
three `i64` words: the direct (C-compatible) entry, the closure-ABI entry, and
the environment pointer.  The closure ABI is the declared parameter list plus
one trailing `ptr` environment (after the hidden sret pointer for `str`,
`struct` and `enum` results).  Every environment word is an `i64`: integers as
themselves, a `float` as its bit pattern, narrow integers/bools widened,
strings and aggregates copied by value into `malloc`ed storage and held as a
pointer, arrays and closure values as the pointer they already are.  A
lambda's prologue allocates its hidden local slots in the entry block and
fills them from the environment words, so its body needs no special case
after that.  Every free Vela `def` gets a generated thunk with the closure ABI
that forwards to the direct function, so a named function and a lambda are the
same closure value to a call site.  A call through a function value reads
words 1 and 2, builds the closure signature, appends the environment argument
and emits an indirect call.  Closure records and environments are allocated
with `malloc` and, like the rest of Vela's current memory model (there are no
destructors or GC yet), are not freed.

The direct entry (word 0) is what a function value is converted to when it
crosses an `extern c` boundary as an `int` (for example the thread entry point
in `library/std/src/thread/mod.vel`): for a named `def` it is the function's
direct address, so such a value remains a valid C callback.  A lambda's word 0
is 0: a capturing closure needs an environment and cannot be called through the
plain C ABI, so a lambda must not be passed to an `extern c` parameter that
expects a raw function address.  This is a documented boundary of the current
slice, not an implicit conversion.

## Limits in this slice

* A call's callee must be a name or a method (existing Vela rule).  A call
  whose result is called immediately (`make(1)(2)`, or
  `(lambda(x: int) -> int: x)(1)`) is refused by the resolver: bind the function
  value to a variable first.
* Typing is explicit: lambda parameters and result types are not inferred.
* Capture is by value only; mutable-reference capture, move capture and
  ownership/lifetime checking are later stages (`TYPE_SYSTEM_AUDIT`).
* A lambda cannot be `async` (`await` stays confined to `async def` bodies).
* A lambda cannot be a C callback through `extern c` (see word 0 above).
* Function values have no printable spelling and no structural equality.
* `defer` blocks are a `def`-body feature and are refused inside a lambda
  body by the parser.
* Interpreter closure environments are never reclaimed; LLVM closure records
  and environment storage are `malloc`ed and never freed.

## Tests

`tests/cases/core/lambda_basic.vel`, `lambda_capture.vel` and `lambda_str.vel`
are `run` cases: the interpreter and the native LLVM binary must print the same
bytes (`tests/golden/*.out`).
