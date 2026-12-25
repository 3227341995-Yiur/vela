# Vela roadmap and measurement targets

Vela is a new language and does not owe compatibility to prototype 0.1. It should
be **simple and pleasant like Python**, while competing on native performance,
concurrency, safety and compiler speed. This roadmap replaces historical plans
and session logs; it distinguishes measured facts from targets.

## 1. Owner targets

| Target | Meaning | Current status |
|---|---|---|
| Python-like ease | Simple, readable, familiar convenience: `async/await`, string interpolation/concatenation, `print`, `for`, imports, destructuring, minimal ceremony; new features do not expose compiler internals. | A design requirement, not a benchmark. Keep the convenient surface; rework implementation. |
| Runtime faster than C++ | On declared workloads, machine and optimisation level, Vela native code beats equivalent C++. Report ties/losses and variance. | **Measured 2026-12-25 (`c373a46`), no superiority claim.** With LLVM `default<O2>` enabled, Vela is ~2.08× faster than its `691819c` self on matmul but still ~15% slower than MSVC `/O2` C++ serial; sieve is at parity with unchecked C++. Raw data and limits: [baseline](PERFORMANCE_SAFETY_BASELINE.md). |
| Safety at least comparable to Rust | Safe Vela has no memory unsafety or silent UB: checked indexing/overflow/conversion, no null/raw addresses in safe code, no use-after-free, audited FFI. | **Target, not certified.** Bounds/overflow/narrowing tests pass, but ownership/move is not in this tree and `mem`/`extern c` remain escape hatches; measured limits: [baseline](PERFORMANCE_SAFETY_BASELINE.md). |
| High concurrency, low latency, low footprint | Many async tasks/connections over few OS threads; low p50/p99 tail latency, small per-task and idle memory. | **Target, not measured.** Current thread-per-task prototype is not the design. |
| Compile speed 100× faster than Rust | On matched source, toolchain and workload, Vela compilation wall time is 100× lower than rustc. | **Aspirational target; no matched baseline yet.** Small-program build times are recorded in the 2026-12-25 baseline; whole-compiler `default<O2>` IR emission costs 19–20 s per generation there. Report the real ratio if smaller. |

The 100× target is not a slogan. Only reproducible measurement under the protocol
below counts.

## 2. Measurement protocol

- **Runtime**: CPU, RAM, OS, LLVM version, optimisation level, exact source
  revisions, inputs, threads and device; report median/best/worst. Compare the
  same algorithm and same check semantics (not checked Vela against unchecked C++
  without saying so).
- **Concurrency/latency/footprint**: state task/connection counts and rate limits;
  report p50/p95/p99 latency, throughput, peak resident memory, per-task memory,
  idle footprint and scheduler/thread counts. Verify cancellation and shutdown.
- **Compile time**: separate cold and warm builds; state compiler versions,
  flags, source lines, front-end and LLVM/LTO time, exact command. Rust comparison
  compiles equivalent work with the same optimisation/output target.
- **Safety**: each claim names a refusal case, expected diagnostic, and whether
  interpreter and LLVM both enforce it. Unsafe FFI is counted separately.
- Raw results live beside benchmarks or in dated reports. Documents link raw data;
  they do not substitute prose for measurement.

## 3. Milestones

### P0 — Repository and native backend (this tree)

- Standard layout: `compiler/`, `runtime/`, `library/std/src/`, `examples/`, `tests/`,
  `benchmarks/`, `tools/`, `docs/`. Standard-library modules live only under
  `library/std/src/`; examples live only at top-level `examples/`.
- Removed IDEA plugin, GUI/IDE demos, research harnesses, historical plans and the
  old C backend. Removed commands have no compatibility alias.
- LLVM is the only native backend. The build checks an LLVM IR fixpoint between
  two compiler generations; tests check interpreter/LLVM agreement.
- Bootstrap C is a checked-in bootstrap snapshot, not a code generator.
- Current prototype `async/await`, string concatenation/interpolation, `print` and
  other convenience syntax remain. They are redesign work, not removed features.
- First language pass (implemented and tested): `elif` chains work (including
   newline chains); `parallel for` and `pure` are removed from the lexer,
   parser, checker and back end, and the clean bootstrap seed was regenerated.
   The typed trait system, typed async runtime and Unicode string redesign
   are still ahead.

### P1 — Language 0.2 specification

- Turn [REDESIGN.md](REDESIGN.md) into normative syntax, type and runtime rules.
- Specify generics/traits, modules, `Result`/`Option`/`?`, string model, typed
  formatting and `Writer`, and typed `Future[T]`/`Task[T]`.
- Write positive and negative conformance cases before implementation, including
  Unicode string indexing/slicing, f-string format errors and async cancellation.

### P2 — Front end and convenience semantics

- Implement generics/traits, complete call/assignment checking, real module
  namespaces. Keep `async/await`, string `+`/`+=`, `f"..."`, `print`, `elif`,
  `pass`, destructuring and `errdefer` convenience; lower them through shared
  trait and runtime interfaces, not compiler per-type tables.
- Withdraw only the old `parallel for` prototype until typed tasks/parallel
  iterators and sharing rules are ready. Easy parallelism remains a goal.

### P3 — Runtime and standard-library slice

- Typed M:N async runtime with cancellation, timeouts, task groups, channels,
  backpressure and measured low footprint/tail latency.
- Unicode `str`, owning `String`/builder, typed interpolation and formatting,
  `io.Writer`; `Result`/`?`. Compiler and std migrate first.

### P4 — Evidence

- Repeatable runtime benchmarks vs C++.
- Concurrency/throughput/p99 latency/memory benchmarks.
- Compile-time benchmarks vs rustc with cold/warm breakdown.
- Safety corpus around the new semantics, checked on all executors.
- Report targets honestly until gates pass.

## 4. Non-goals

- Removing Python-like convenience features to appear minimal.
- Preserving 0.1 prototype syntax or a second C backend.
- Shipping IDE plugins/GUI here.
- Adding public library behavior as compiler builtin/type switches.
- Claiming speed/safety from prose or cherry-picked samples.
