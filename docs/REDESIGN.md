# Vela 0.2 language redesign · RFC

**Status: proposal, not implemented.** This file sets constraints and acceptance
criteria for the next language surface; it does not claim that the current
compiler already has these features. Prototype 0.1 syntax has no compatibility
promise. The repository layout and the single LLVM backend have been consolidated
first; language-level breaking changes follow this document in phases.

## 1. Why redesign instead of adding patches

The 0.1 prototype hard-codes too much language and library semantics in the
compiler:

- **Strings are a pile of special cases.** `str` is a byte blob; `+`/`+=` are
  overloaded as concatenation; `f"..."` is split into `concat`/`to_str` during
  lexing; braces cannot be escaped coherently; `to_str` handles a few types,
  refuses `float`, and `to_int`/narrowing are another set of builtin rules.
- **Formatting and `print` dispatch on argument types in the compiler.** What
  `print(a, b)` accepts and how `bool`/`int` become text live in a builtin table.
  Libraries cannot define how their own types display; adding a type means
  editing the compiler.
- **The surface grows by special case.** `async/await` is syntax with limited
  parameter counts and result shapes; `errdefer` depends on the name `Err`;
  `parallel for` is not compilable by the only backend; `addr` exposes an address
  as an integer; `pure` exists mainly for the `parallel for` checker.
- **Modules are text splicing.** Files merge into one namespace; qualified names
  can be omitted. That cannot support libraries, visibility, separate compilation
  or real namespaces.
- **The old second backend is gone.** There is no C code generator, `build-c`,
  `emit-c` or compatibility alias. These issues can no longer be deferred by
  “making it work” on another backend.

This is not a request for more syntax sugar. User-facing semantics have no single
home: strings, display, I/O, errors and concurrency are scattered through parser,
checker, interpreter and backend special cases. The redesign replaces that
surface without keeping 0.1 compatibility.

## 2. Non-negotiable principles

1. **One type system.** The core knows a few primitives, structs, enums, arrays,
   functions and generics. Strings, containers, formatting, iteration, equality
   and ordering come from libraries through traits/generics.
2. **The compiler does not own library formatting rules.** It may provide
   format-string syntax and static checking, but turning a value into text is the
   implementation of that type's trait.
3. **Explicit over implicit.** No implicit numeric conversion, no implicit
   `toString`, no overloaded string `+`, no one-byte-string pseudo-character.
   Allocation, truncation and rounding are visible.
4. **No hidden special cases.** Builtins shrink to irreducible runtime
   primitives; public APIs live in the standard library. Every new language
   special case must have a type/interface explanation.
5. **Safety is checked, not documented.** Compile-time errors are diagnosed at
   compile time; runtime checks have one semantic definition across executors.
   FFI is a boundary, not an escape from language safety.
6. **Performance claims need evidence.** Every claim names machine, toolchain,
   inputs, optimisation level, cold/warm state and raw measurements. Without
   data it is a target, not a fact.

## 3. Strings, interpolation, formatting and I/O

### 3.1 String model

- `str` is an **immutable UTF-8 text view** (slice): pointer plus byte length,
  no ownership, no extension. Byte length and codepoint count are distinct.
- `String` is an owning mutable builder in the standard library, created with
  an explicit allocator/arena context. Only builder operations allocate or grow;
  `+` cannot silently allocate permanent arena memory.
- `bytes` is a separate byte-sequence type for program data. Text is not a byte
  blob with arithmetic attached. Indexing `str` does not return a one-byte `str`;
  characters are visited through an explicit decoder/iteration API, with a
  defined invalid-UTF-8 policy.
- Strings do not implement arithmetic `+` and have no implicit `to_str`.
  Concatenation is `strings.concat(a, b)` or a builder; slicing returns a view.
  Out-of-range slicing is explicit (refused by default, not silently clamped).

### 3.2 Typed interpolation and formatting

The next language may keep readable interpolation, but it is **a standard-library
formatting interface checked by the type system**, not string assembly in the
lexer:

```vela
# target syntax sketch; not implemented yet
use std.fmt

let who: str = "Luna"
let count: int = 3
let line: str = fmt"Hello, {who}: {count} items"

let fixed: str = fmt.format("{who}: {count:04d}", who, count)
```

- `{expr}` and format specifiers are parsed by the fmt interface. Every argument
  must implement `Display` / `Format` (or equivalent traits); absence is a type
  error, not a runtime surprise or a numeric fallback.
- Brace escaping is a first-class rule (for example `{{` / `}}`). The lexer does
  not parse expressions and does not emit hidden `concat`/`to_str` calls.
- The format string is checked at compile time for matching placeholders and
  arguments. Format rules belong in the standard-library specification, not in
  a `print` switch.
- Float display, precision, NaN/Inf and rounding have one explicit specification,
  identical for every executor.

### 3.3 I/O and `print`

- There is no compiler builtin `print` accepting arbitrary numbers and types.
- The standard library defines a small `Writer` interface (`write_str`, etc.);
  stdout, buffered output and files implement it.
- `io.println<T: Display>(out, value)` is an ordinary generic library function.
  If `print` remains it is a convenience wrapper over stdout and is not in the
  builtin table.
- I/O failure uses `Result`/`?`; a compiler `print` special case cannot hide it.

## 4. Other parts that must be reworked

- **Generics and traits are first-class.** Type parameters, trait bounds and
  static/dynamic dispatch are defined before display, iteration, equality,
  ordering and containers. A builtin table must not simulate polymorphism.
- **Error handling.** `Result[T, E]` and `?` propagation; the `errdefer` magic
  keyed on the variant name `Err` is removed. Fallible functions declare failure
  in their result type; the checker enforces it without naming conventions.
- **Modules and namespaces.** Real module units, `use` imports, public/private
  visibility and stable symbol names. Files are not flattened into one scope.
  The compiler-source concatenation is a temporary bootstrap tool to be replaced.
- **Concurrency.** Remove `async/await` from the core syntax first; design
  standard-library threads/executors and shared-state rules (`Send`-like).
  `parallel for` is not a language feature until the LLVM threading model and
  proof rules exist. `pure` is either soundly enforced or deleted.
- **FFI and addresses.** `addr` does not expose integer addresses in safe code.
  C ABI declarations live in audited system modules with explicit value/lifetime
  contracts. FFI cannot hand back a pointer that bypasses checks.
- **Nullability and ownership.** Keep `null` absent; explain owned `String` and
  containers against the arena/value semantics in the type system instead of
  calling leaks “permanent memory”.
- **Complete checking.** Function arguments, returns, assignments, fields and
  narrowing stores all get deterministic diagnostics in `check`; a backend must
  never be the first to discover a type error.

## 5. Order and acceptance

1. **P0 repository and backend** (done in this tree): consolidated layout, one
   LLVM backend, no IDE/plugin residue, IR fixpoint and conformance baseline.
   Open language issues remain.
2. **P1 specification**: turn this document into executable grammar/type rules.
   Write positive and negative tests for generics/traits, modules, errors and
   strings before implementation.
3. **P2 front end**: generics, traits, complete call/type checking, module
   visibility. Removed special cases (`+` for strings, f-string lowering,
   variadic `print`, `to_str`, `errdefer`, `parallel for`, `addr`) have no
   compatibility layer.
4. **P3 vertical stdlib slice**: `str`/`String`, `fmt`, `io.Writer`,
   `Result`/`?`, with the compiler and stdlib as first users; examples, docs and
   tests move in the same change.
5. **P4 measurement and safety gates**: fixed-machine benchmarks for runtime and
   compile speed, rejection corpus for unsafe code. No old numbers or slogans.

Every phase requires rejection tests, positive interpreter/LLVM agreement cases,
updated public documentation and a structural/grep check that removed special
cases are actually gone.

## 6. Explicit non-goals

- Compatibility aliases for 0.1 prototype syntax;
- keeping the C backend as a fallback;
- shipping an editor plugin, GUI or demo IDE in this repository;
- claiming “faster/safer” through documentation edits, added special cases or
  cherry-picked micro-benchmarks.
