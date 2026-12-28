# Vela roadmap and measurement targets

Vela is a new language and does not owe compatibility to its 0.1 prototype. It
should be **simple and pleasant like Python**, while competing on native
performance, concurrency, safety and compiler speed. This roadmap replaces
historical plans and session logs; it distinguishes the measured baseline,
work in progress and targets. Nothing planned is reported as done.

## 0. Current priority and baseline (main `12f0a00`, 2026-12-28)

**The single highest priority is complete Vela self-hosting**: the compiler,
runtime semantics and standard library come from Vela source or
Vela-compiler-generated code, and bootstrap/build/test/check run as Vela tools,
with only a minimal reproducible seed plus the unavoidable platform ABI. In
parallel, the project/package directory structure is being aligned with
Rust-style conventions while **keeping Vela's own package manager**
(`vela-pkg`, `vela.pkg`, `vela.lock`, `[dependency.<name>]`). The strict
definition, remaining non-Vela inventory and staged acceptance gates are in
[SELFHOST_CLOSURE.zh-CN.md](SELFHOST_CLOSURE.zh-CN.md) (Chinese).

Measured repository facts at `12f0a00`:

| Fact | Value |
|---|---|
| C runtime exports | **0** (0 `vela_llvm_*` + 0 raw `vela_*`) |
| Runtime C files | `runtime/vela_runtime.h` and `runtime/vela_llvm_runtime.c` deleted; the linker no longer receives a runtime object; `runtime/` keeps only the LLVM-C shim: `vela_llvm_shim.c` (3,162 lines) and `.h` (763 lines) = 3,925 lines, 102 declarations |
| Compiler | `compiler/src/*.vel` in Vela; LLVM is the only native backend |
| Benchmarks | C++ sources (`benchmarks/matmul.cpp`, `sieve.cpp`) and old benchmark `.ps1` scripts deleted; `benchmarks/` holds only Vela sources and historical raw results |
| IR fixpoint | **49,987,412 bytes identical** |
| Full suite | **460 passed / 0 failed** (460 checks, 868 captures, including `selfhost_fixpoint`) |
| Seed | `compiler/bootstrap/vela-seed.exe.gz`, precompiled native compiler, 2,510,943 bytes, SHA-256 `48CD060BE327FB574914DE666B6E89B121A6BE10A9D7E1EBBBF3A6056E3E6D8C` |
| Repository gate | `checkrepo` ok; 1011 tracked files |

Still present and not cleared — do not report these as done: the LLVM-C shim C
files; five PowerShell scripts (`tools/build.ps1`, `tools/check-repository.ps1`,
`tools/fetch-llvm.ps1`, `tools/gen-shim-decls.ps1`, `tests/run.ps1`); MSVC
`cl.exe`/`vcvars64`, LLVM 23.1.1 (`LLVM-C.dll`, `lld-link`, headers) and Windows
SDK/UCRT libraries in the build; the precompiled seed; Windows-only platform
assumptions. **Zero C runtime exports is not "zero C files" and not "complete
self-hosting".**

Current work (2026-12-28):

- **P0 self-hosting closure, in progress**: task-32 shim-dev — port the LLVM-C
  shim C to Vela and delete the last C sources if feasible; task-33
  bootstrap-dev — Vela-native build/test/check/bootstrap tools, remove
  PowerShell and MSVC `cl`, make the seed minimal and reproducible; task-35
  docs-dev — roadmap, closure plan and status sync.
- **P1 directory layout, in progress**: task-34 layout-dev — Rust-style
  project/package directory structure alignment: repository `benchmarks/` to
  `benches/`, standard package scaffold `src/`, `tests/`, `examples/`,
  `benches/`, with Vela's own package manager and manifest format unchanged.
  Not migrated at `12f0a00`.
- **Paused / backlog**: task-25 safe `&T`/`&mut T` references and lifetimes
  paused until the self-hosting mainline lands; task-19 compile speed and
  task-15 builtin/diagnostic/syntax backlog remain pending.

## 1. Owner targets

| Target | Meaning | Current status |
|---|---|---|
| Python-like ease | Simple, readable, familiar convenience: `async/await`, string interpolation/concatenation, `print`, `for`, imports, destructuring, minimal ceremony; new features do not expose compiler internals. | A design requirement, not a benchmark. Keep the convenient surface; rework implementation. |
| Runtime faster than C++ | On declared workloads, machine and optimisation level, Vela native code beats equivalent C++. Report ties/losses and variance. | **Measured 2026-12-25 (`c373a46`), no superiority claim.** With LLVM `default<O2>` enabled, Vela is ~2.08× faster than its `691819c` self on matmul but still ~15% slower than MSVC `/O2` C++ serial; sieve is at parity with unchecked C++. The C++ comparison sources were removed at `12f0a00`; a fresh matched rerun is required before any current-tree claim. Raw data and limits: [baseline](PERFORMANCE_SAFETY_BASELINE.md). |
| Safety at least comparable to Rust | Safe Vela has no memory unsafety or silent UB: checked indexing/overflow/conversion, no null/raw addresses in safe code, no use-after-free, audited FFI. | **Target, not certified.** Bounds/overflow/narrowing tests pass and an ownership/move slice is merged, but safe `&T`/`&mut T` references, lifetimes/NLL and `Drop` are absent (task-25 paused); `mem`/`extern c` remain escape hatches. Measured limits: [baseline](PERFORMANCE_SAFETY_BASELINE.md). |
| High concurrency, low latency, low footprint | Many async tasks/connections over few OS threads; low p50/p99 tail latency, small per-task and idle memory. | **Target, not measured.** Current async is single-thread cooperative FIFO (typed Future/Promise, cancel, TaskGroup); M:N scheduling, Send/Sync and tail-latency/footprint measurements are not done. |
| Compile speed 100× faster than Rust | On matched source, toolchain and workload, Vela compilation wall time is 100× lower than rustc. | **Aspirational target; no matched rustc baseline yet.** Small-program build times are recorded in the 2026-12-25 baseline; whole-compiler `default<O2>` IR emission costs 19–20 s per generation there. task-19 is pending. Report the real ratio if smaller. |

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

### P0 — Complete self-hosting closure (highest priority; in progress)

**Goal:** the Vela compiler, runtime semantics and standard library are sourced
from Vela or generated by the Vela compiler; bootstrap/build/test/check run as
Vela tools from a minimal, reproducible seed; the repository contains no C/C++
implementation of Vela semantics, and only unavoidable platform ABI remains.

#### P0.1 LLVM-C shim → Vela (task-32, in progress)

- Port `runtime/vela_llvm_shim.c/.h` (3,925 lines, 102 declarations) to Vela
  using typed raw pointers and `unsafe extern c`.
- Remove the C shim and its header, and remove the `gen-shim-decls.ps1`
  dependency if feasible. The repository should have no C/C++ source except a
  truly unavoidable minimal ABI; any such exception must be listed with its
  reason and acceptance criterion, not counted as removed.
- Acceptance: no C shim remains (or the documented minimal exception does);
  Vela compiler builds and runs; fixpoint byte-identical; full suite green with
  no regressions from 460/0 (868 captures); `checkrepo` ok; seed size/SHA-256
  updated and recorded.

#### P0.2 Vela-native bootstrap/build/test/check tools (task-33, in progress)

- Move bootstrap, build, test and check logic into Vela tools runnable by the
  seed.
- Remove PowerShell, or reduce it to a minimal documented stage0 wrapper;
  eliminate the MSVC `cl.exe`/`vcvars64` dependency by locating Windows SDK/UCRT
  libraries and invoking `lld-link` with explicit library paths. Compiling the
  shim C with `cl` is allowed only until P0.1 lands.
- The seed becomes the single documented prebuilt stage0 asset; its
  reproducibility and minimality are part of the deliverable.

#### P0.3 Minimal, reproducible seed (task-33, in progress)

- Keep exactly one tracked bootstrap binary (`compiler/bootstrap/vela-seed.exe.gz`),
  containing the bootstrap compiler only — not LLVM, prebuilt standard-library
  caches, test artifacts or a second compiler.
- Record its size and SHA-256 and document how it is rebuilt from the previous
  generation. A rebuild must reproduce the fixpoint; binary hash reproducibility
  is reported with its exact conditions (for example compression metadata) rather
  than assumed.
- The seed is a cold-start stage0, not a production backend.

#### P0.4 Documentation and gates (task-35 + lead)

- Keep this roadmap, [SELFHOST_CLOSURE.zh-CN.md](SELFHOST_CLOSURE.zh-CN.md),
  [FEATURE_GAP_MATRIX.zh-CN.md](FEATURE_GAP_MATRIX.zh-CN.md) and layout docs in
  sync with measured facts.
- Every remaining non-Vela file and external dependency is listed with its role
  and removal/replacement acceptance criterion.

#### P0 exit gates (measured, not prose)

- C runtime exports are 0, and no C/C++ source implements Vela runtime or
  toolchain semantics. Ideally the repository has zero C/C++ source; any
  unavoidable minimal ABI exception is inventoried with evidence.
- A clean checkout plus the documented seed and unavoidable LLVM/SDK dependencies
  can run bootstrap/build/test/check through Vela tools. PowerShell is removed or
  limited to a minimal documented stage0 wrapper; no MSVC `cl.exe`/`vcvars`
  dependency.
- LLVM IR fixpoint is byte-identical; the full suite is green with no regression
  from 460/0 (868 captures); `checkrepo` is ok.
- Seed size and SHA-256 are recorded and its rebuild is reproducible under the
  documented procedure.
- Docs are updated; the shim, seed, PowerShell or MSVC-driven build are never
  described as cleared before they are.

### P1 — Rust-style project/package directory structure (in progress, task-34)

**Goal:** align the repository and generated project layout with mature Rust
conventions, without replacing Vela's own package manager or manifest format.

- Keep `compiler/`, `library/std/src/`, and Vela's package manager:
  `vela-pkg`, `vela.pkg`, `vela.lock`, `[dependency.<name>]`. This is directory
  structure alignment, not a clone of another language's package format.
- Target: repository `benchmarks/` becomes `benches/`; `vela new` scaffolds the
  standard `src/`, `tests/`, `examples/`, `benches/`; fixtures, manifest/goldens
  and path references are updated accordingly.
- Status at `12f0a00`: not migrated (the tree still uses `benchmarks/`,
  `vela.pkg` and the current workspace fixture layout). task-34 is in progress;
  layout-dev owns the PACKAGES/README/ARCHITECTURE path updates. task-35 does not
  claim this migration.
- Acceptance: the path mapping is documented; scaffold and fixtures match; full
  suite, fixpoint and `checkrepo` are green; remaining deviations are listed
  honestly.

### P2 — Language, runtime, safety and evidence (after the P0/P1 mainline)

#### P2.1 Language 0.2 specification and frontend

- Turn [REDESIGN.md](REDESIGN.md) into normative syntax, type and runtime rules;
  write positive and negative conformance cases before implementation, including
  Unicode string indexing/slicing, f-string format errors and async cancellation.
- Implement generics/traits (generic enums/methods, trait objects, default
  methods, supertraits, associated types), module/re-export rules,
  `Result`/`Option`/`?`, the string model, typed formatting and `Writer`, typed
  `Future[T]`/`Task[T]`. Keep Python-like convenience (`async/await`, string
  `+`/`+=`, `f"..."`, `print`, `elif`, `pass`, destructuring, `errdefer`)
  lowered through shared trait/runtime interfaces, not compiler per-type tables.
- Builtin cleanup, error/diagnostic unification and syntax completion (task-15):
  move print/math/string/array/io/env/process primitives to typed stdlib APIs;
  default/keyword/varargs/splat, comprehensions, decorators/context managers,
  literal/operator/slice surface, typed parallel-for/structured iteration.

#### P2.2 Safety and memory model

- Resume task-25: safe `&T`/`&mut T` references, lifetimes/NLL borrow checking,
  alias constraints across calls/returns/fields/arrays, `Drop`/partial moves,
  true non-null references. Raw pointers are not safe references.
- Harden the FFI boundary: capability values/handles and their lifetimes,
  module-level policy, unsafe methods, typed pointer ABI; reduce `mem`/`extern c`
  escape hatches from safe code.

#### P2.3 Async and concurrency

- Complete async methods, `async lambda`, arrays/fields of Future, cancellation
  timeouts/reason classification, task-local cancellation, group result streams,
  cancellation points in blocking calls, long-running record reclamation/GC.
- Static Send/Sync and a typed M:N runtime with cancellation, timeouts, task
  groups, channels and backpressure; measure low footprint and tail latency and
  verify cancellation/shutdown.

#### P2.4 Runtime and standard library

- Unicode `str`, owning `String`/builder, typed interpolation and formatting,
  `io.Writer`; `Result`/`?`; migrate compiler and std first.
- Mature stdlib: hashed Map/Set/Deque/Heap, file metadata/async IO, JSON/HTTP/TLS,
  timezone, logging, test framework, random, compression, unified error model;
  see STD_AUDIT, TEXT_FMT_IO and OWNED_TEXT_COLLECTIONS_FILEIO.

#### P2.5 Cross-platform

- Replace Windows-only OS ABI usage (Win32/UCRT specifics) with a portable
  platform layer for Windows, Linux and macOS; portable build/test/check tools
  and CI; only the unavoidable OS ABI remains isolated.

#### P2.6 Performance, compile speed and evidence

- Runtime benchmarks vs C++ on declared workloads, machine and optimisation
  level; report ties/losses/variance. C++ counterparts were removed at
  `12f0a00`; restore or add matched counterparts under `benches/` before
  claiming a current-tree result.
- Concurrency/throughput/p99 latency/memory benchmarks.
- Compile-time benchmarks vs rustc with cold/warm breakdown, compiler versions,
  flags, source lines, front-end and LLVM/LTO time. Add phase instrumentation and
  real architecture work (task-19: incremental module/front-end cache, parallel
  lowering where safe, avoiding O2 on cold debug/test builds where appropriate,
  removing duplicate work, faster IR pipeline, caching stdlib/type info). The
  100× target is aspirational; report the real ratio if smaller.
- Safety corpus around the new semantics, checked on interpreter and LLVM; raw
  unsafe FFI is counted separately. Report targets honestly until gates pass.

## 4. Non-goals

- Removing Python-like convenience features to appear minimal.
- Preserving 0.1 prototype syntax or a second C backend.
- Shipping IDE plugins/GUI here.
- Adding public library behavior as compiler builtin/type switches.
- Claiming speed/safety/self-hosting from prose, cherry-picked samples or
  unmeasured gates.
- Replacing Vela's own package manager/manifest with another language's format;
  only directory-structure conventions are borrowed.
- Treating the precompiled seed, LLVM-C shim or PowerShell/MSVC-driven build as
  complete self-hosting.
