# Convenience syntax: comparison chains, conditional expressions, for-in

Status: implemented end to end (parser, resolver, checker, interpreter, LLVM)
in the self-hosted compiler.  The interpreter and the native program are both
checked against the same goldens; see the cases named in each section.
`for ... in` here is syntax over arrays and `str`, not yet a generic iterator
protocol.

## Chained comparisons

`a < b < c` means `a < b and b < c`, with Python's evaluation rules:

- every operand is evaluated at most once, left to right; the middle operand is
  the same value on both sides of the chain and is never re-evaluated;
- evaluation short-circuits: `c` is not evaluated when `a < b` is false;
- every adjacent pair is checked by the same rule as the corresponding binary
  comparison, including the int-literal fit rule (`0 < b < 10` with `b: u8`);
- the result is a `bool`.

All six comparison operators chain in any combination.  `str` and `bool`
operands only support `==` / `!=`, so a chain over them must use those.
`not`, `and` and `or` keep their usual precedence: `a < b < c and d` is
`(a < b < c) and d`.  A single comparison keeps the AST shape and behaviour it
always had; a chain is a separate node, so both `1 < 2` and `1 < 2 < 3` work.

Tests: `chained_compare` (`run`), `sugar_syntax` (`dumps`).

## Conditional expression

`a if cond else b` evaluates `cond` (which must be `bool`, exactly like an
`if` statement's condition), then evaluates and yields exactly one arm.  The
untaken arm is never evaluated.  It has Python's precedence: it is looser than
`or` and right-associative, so `1 + 2 if c else 3 + 4` is
`(1 + 2) if c else (3 + 4)` and `a if c else b if d else e` nests to the
right.

The two arms must have the same type -- the whole type, including which struct
or enum, and an array's length.  There is no implicit join between numeric
widths here: `1 if c else 2.0` is a type error; make the types equal
explicitly.

Test: `conditional_expr` (`run`).

## for ... in

```
for x in xs { ... }     # xs: Array[T, N]    -> x: T
for ch in s { ... }     # s: str            -> ch: str
```

- The iterable is evaluated once, before the first iteration.
- An array is walked in index order, `0 .. N-1`; `x` has the element type:
  `int`, `i32`, `u8`, `float` (an `f32` element arrives as `float`), `bool`,
  `str`, the struct itself, or the enum itself.
- A `str` yields one-byte `str` values, exactly the value `s[i]` gives.
- The loop variable is a new read-only binding in the loop's own scope; it may
  shadow an outer name like any block local and needs no type annotation.
  A struct/enum element is copied into it (a value, not a view of the array).
- `break` and `continue` behave as in the range loop.  Nested loops and loops
  over parameters work.
- `for i in range(...)` is unchanged.

Tests: `for_in_array`, `for_in_string`, `module_sugar` (`run`),
`for_in_type_error` (`refuse`).

What this is not (yet): there is no iterator trait or generic `Iterator`
protocol behind `for ... in`.  It is defined only for a `str` and for an
`Array[T, N]`, and the loop variable's type is inferred statically from the
iterable's type.  There is no tuple destructuring in the loop header, no
`for ... else`, and no generator.

## Known gaps and limits

- The LLVM backend lowers `for x in arr` only when the iterable is a local
  variable (or parameter) name: array values are not first-class in that
  backend, so `for x in make_array()` or `for x in holder.field` is refused by
  the backend.  The interpreter handles those shapes.  A `str` iterable may be
  any expression the backend can already build as a `str`.
- A conditional expression whose arms have type `Array[...]` is refused by the
  checker: array values only exist through a named binding in Vela 0.1.
- `for ... in` over a local array with zero elements is unreachable through the
  LLVM backend today because `Array[T, 0]` declarations are not compiled (an
  existing limit, not specific to for-in).
- `None` arms in a conditional still hit the LLVM backend's existing "`None`
  is not a value" limit.

## How it is implemented

- Parser: comparison chains are node 49 with node-50 links (`parse_cmp`); the
  conditional is node 48 (`parse_expr`); `for x in it` is node 51
  (`parse_for`).  A single comparison remains node 30.
- Resolver: walks the new nodes; for a foreach it computes the loop variable's
  packed element type from the iterable (`iter_elem_packed`) and stores it in
  NT_LIT (plus NT_SLOT for the frame slot) on the foreach node.
- Checker: checks every link with the same `ck_compare_pair` the binary
  comparison uses; requires the conditional's condition to be `bool` and both
  arms to have the same packed type; pushes the foreach variable with its
  element type.
- Interpreter: evaluates chains with a previous-cell that becomes the next
  left operand; evaluates the condition then one arm; `exec_foreach` walks a
  str/array with `elem_load` and value copies.
- LLVM: `ll_cmp_vals` is shared by single comparisons and chain links;
  `ll_cmp_chain` uses one SSA value per middle operand and branches to a
  single exit when a link is false; `ll_ifexpr` stores one arm into an
  entry-block result slot; `ll_foreach` lowers to an index loop with an
  entry-block index slot and element-type-aware loads (including str, struct,
  enum and f32).
- Dump: the new nodes print as `ifexpr`, `cmpchain` and `foreach`.
