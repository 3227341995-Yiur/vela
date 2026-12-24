# Vela 0.2 language redesign · RFC

**Status: design target; first breaking step landed, the rest is not implemented.**
Vela keeps Python-like convenience while giving its semantics one coherent type
system, runtime and implementation. Prototype 0.1 syntax has no compatibility
promise. Landed so far: `elif` chains work; `parallel for` and `pure` are removed
from lexer, parser, checker, back end, tests and the bootstrap seed. `async/await`,
string concatenation/interpolation and `print` remain and pass their tests.

## Why redesign

The problem is not that Vela has convenient features. It is that 0.1 implements
them as scattered compiler special cases:

- `f"..."` is lowered in the lexer into `concat`/`to_str`, with incomplete brace
  escaping and formatting rules.
- String `+`/`+=`, `to_str` and `print` dispatch on types inside compiler builtin
  tables and each back end.
- `async/await` is syntax with small slice limits (few int arguments/results) and
  one OS thread per task; it cannot target high concurrency, low latency and low
  footprint.
- `str` is counted in bytes, indexing yields a one-byte `str`, `substr` clamps
  silently; `len` mixes bytes and characters.
- `errdefer` depends on a result variant named `Err`; modules, errors, memory and
  FFI rules leak into several compiler stages.
- `parallel for` only compiled on the retired C backend and is refused by LLVM;
  the proof covers only narrow index/pure-call shapes.

The redesign preserves the convenient surface and moves its meaning into traits,
generics, a typed runtime and standard-library interfaces. The compiler must not
decide how built-in values display or how work is scheduled per backend.

## Keep the Python-like surface

| Convenience | 0.2 semantics and implementation direction |
|---|---|
| `f"..."` interpolation | Keep arbitrary expressions, format specifiers and `{{`/`}}` escapes. Compile-time parsing delegates conversions to `Format`/`Display`; no lexer-level `to_str`/`concat` switch. |
| String `+` / `+=` | Keep `str + str` and `+=` on mutable bindings; never mix numbers implicitly. Result stays an immutable `str`; runtime may use builders/ropes/in-place reuse so loops do not become quadratic or leak unbounded memory. |
| `print(...)` | Keep multi-value convenience. It is a thin generic wrapper over formatting + `Writer`, not a builtin table maintained in every backend. I/O errors use explicit results. |
| `to_str` conversions | No compiler type switch. `Display`/`Format` trait implementations define text for ints, floats, bools and user types; float precision/NaN/Inf has one spec. |
| `async` / `await` | **Stay in the core syntax.** `async def` returns a typed `Task[T]`/`Future[T]`; `await` yields `T`. No int-only/fixed-arity slice. One M:N coroutine scheduler/event loop, cancellation, timeouts, structured concurrency and backpressure aim at high concurrency, low tail latency and small footprint; interpreter and LLVM agree. |
| `for ... in`, `break`, `continue`, `pass`, `elif` | Keep the familiar forms; implement `elif` instead of only reserving a rejection token. Iteration is a generic trait protocol. |
| `import`, `from ... import ... as ...` | Keep the syntax; add real modules, namespaces and visibility. No flattened file splicing. |
| `defer` / `errdefer` | Keep cleanup convenience; `errdefer` is defined by the function's `Result` type, not the spelling of variant `Err`. |
| Multiple assignment / destructuring | Keep Pythonic unpacking; specify field order/named patterns and mismatch errors explicitly. |
| `struct`/methods, `enum`/`match` | Keep and complete. Payloads may be any valid type; exhaustiveness is checked; no valid program is rejected only by one back end. |

Syntactic sugar should stay small, readable and familiar. New advanced features
must reduce user effort, not require understanding compiler stages or backends.

## Strings, interpolation, formatting and I/O

- **`str` is an immutable Unicode text value**, indexed and iterated by character.
  `bytes` is the separate byte sequence for binary work. `s[i]` returns a text
  character, not a one-byte `str`.
- **`String`/builder** owns a growable buffer for hot loops and explicit reuse.
  `str + str` still yields an immutable value; rope/structural sharing/in-place
  builders are implementation choices with defined value semantics. `+=` works on
  mutable bindings. Allocation/growth is measurable.
- **Slicing** is a text view with explicit boundary rules; out-of-range fails
  rather than silently clamping. Explicit clamped APIs are separate. Arrays follow
  the same rule.
- **Interpolation** stays `f"Hello, {name}: {count:04d}"`. Placeholders compile to
  `Display`/`Format` calls; a missing trait/type mismatch is a compile-time error.
  Escapes, nested expressions and arbitrary function results work. No hidden
  int/bool `to_str` branch.
- **`print`** keeps its familiar call form but uses the same formatting and
  `io.Writer` interface as everything else. Output failures have Result semantics;
  the convenience overload never lives in a backend type switch.
- **Performance**: concatenation/interpolation must not degrade to per-step O(n)
  copies or permanently retained arena garbage. Small-string optimization,
  growable buffers and fused formatting are design goals to benchmark.

## Concurrency and async

- Keep `async/await`; make futures typed: `async def f(...) -> T` produces
  `Task[T]`, and `await task` is statically a `T`. Cancellation/timeout produce
  explicit results, not hidden global state.
- Use M:N scheduling: many tasks multiplex over few OS threads with compact state
  machines/coroutine frames. Targets: many concurrent tasks/connections, low tail
  latency, low resident memory.
- Design structured concurrency, task groups, channels, shared-state ownership and
  `Send`-like rules together with `Result` error propagation. Interpreter and LLVM
  must implement the same semantics.
- Withdraw the old `parallel for` prototype: only the retired C backend compiled
  it and its proof covers a narrow subset. Keep the goal of easy parallel loops;
  reintroduce it after typed tasks, parallel iterators and data-race rules exist,
  as a library API or ordinary sugar over it. No backend exception or `pure` patch.

## Types, errors, modules, memory

- **Generics + traits** underpin public interfaces: display, iteration, equality,
  ordering, containers and `Writer`. Then convenience syntax lowers to them.
- Keep familiar `int`/`float` names with clear fixed widths/platform rules; add
  explicit-width types for systems work. No implicit variable/call/return numeric
  conversions; literal rules are explicit. `Result[T,E]`, `Option[T]` and `?` are
  first-class; no exception escape or error marker by naming convention.
- Overflow, division by zero, shifts, indexing and narrowing have one semantic
  across interpreter and LLVM. Checks disappear only with proofs; speed comes from
  better types/proofs, not disabling safety.
- Real modules, namespaces, visibility and stable symbols. Keep import syntax, end
  global flattening. Compiler-source concatenation is only a bootstrap tool.
- No null/GC does not by itself make memory safe. Specify owned `String`,
  containers, arena/value semantics, escape rules and FFI resource lifetimes.
  Safe code has no integer `addr`. Hot-path memory footprint is a design goal.
- `extern c` is an audited boundary: scalar ABI plus explicit string/view/handle
  conversions and lifetimes; safe code cannot obtain a check-bypassing pointer.
- All calls, returns, fields, assignments, narrowing and enum payloads are checked
  in `check`; a back end must never be the first to find a type error.

## Order

1. **P0 (this tree)**: single LLVM backend, coherent layout, removed unrelated
   product code/one-off scripts, tests and IR fixpoint. The compiler still has its
   prototype `async/await`, string concatenation/interpolation and `print`; they
   were not removed. Their declarations remain compatibility-free redesign work.
2. **P1**: executable grammar/type/runtime rules from this document; positive and
   negative examples for f-strings, Unicode strings, async task typing, cancellation.
3. **P2**: generics/traits, full checking, real module namespaces; preserve
   convenience syntax while lowering it to shared interfaces. Retire only the old
   `parallel for` prototype for now.
4. **P3**: typed async runtime (high concurrency/low latency/low footprint),
   `str`/`String`/`fmt`/`io.Writer`, `Result`/`?`; compiler and stdlib migrate first.
5. **P4**: runtime vs C++, concurrency/tail-latency/memory benchmarks, compile speed
   vs Rust (100× target), safety rejection corpus. No target claim without data.

## Non-goals

- Removing `async/await`, string concatenation/interpolation, `print` or other
  convenience syntax to make the language look simple;
- compatibility aliases for prototype 0.1 or a fallback C backend;
- IDE plugins/GUI in this repository;
- compiler type switches hard-coding formatting/comparison/container operations;
- claiming C++ speed, 100× compile speed or Rust safety from prose or tiny samples.
