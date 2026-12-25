# Convenience syntax: comparison chains and conditional expressions

Status: implemented end to end (parser, resolver, checker, interpreter, LLVM)
in the self-hosted compiler.  The interpreter and the native program are both
checked against the same goldens; see the cases named in each section.

`for ... in` over arrays and `str` is not part of this slice: the typed
iterator protocol work owns that syntax.  The array/str-only `for` this branch
once carried was dropped when that protocol landed.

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

## Known gaps and limits

- A conditional expression whose arms have type `Array[...]` is refused by the
  checker: array values only exist through a named binding in Vela 0.1.
- `None` arms in a conditional still hit the LLVM backend's existing "`None`
  is not a value" limit.
- A comparison chain or conditional expression is an expression, not a loop
  construct; `for ... in` is the iterator protocol's business.

## How it is implemented

- Parser: comparison chains are node 53 with node-54 links (`parse_cmp`); the
  conditional is node 52 (`parse_expr`).  A single comparison remains node 30.
- Resolver: walks the new nodes; the operands and arms are ordinary
  expressions, so their names are bound like any other expression's.
- Checker: checks every link with the same `ck_compare_pair` the binary
  comparison uses; requires the conditional's condition to be `bool` and both
  arms to have the same packed type.
- Interpreter: evaluates chains with a previous-cell that becomes the next
  left operand; evaluates the condition then one arm.
- LLVM: `ll_cmp_vals` is shared by single comparisons and chain links;
  `ll_cmp_chain` uses one SSA value per middle operand and branches to a
  single exit when a link is false; `ll_ifexpr` stores one arm into an
  entry-block result slot.
- Dump: the new nodes print as `ifexpr` and `cmpchain`.
