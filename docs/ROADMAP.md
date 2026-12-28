# Vela roadmap and measurement targets

Vela is a new language and does not owe compatibility to its 0.1 prototype. It
should be **simple and pleasant like Python**, while competing on native
performance, concurrency, safety and compiler speed. This roadmap replaces
historical plans and session logs; it distinguishes the measured baseline,
completed milestones, next work and targets. Nothing planned is reported as
done.

## 0. Current status and measured baseline (main `6d0c60b`, 2026-12-28)

At `6d0c60b` the **P0 complete self-hosting closure** (task-32, task-33) and the
**P1 Rust-style project/package directory structure** (task-34) are completed
and merged; task-35 completed the corresponding docs. The next item is
**task-36: compiler architecture refactor plus FFI/OS boundary redesign**. It is
ready but **not started**: arch-dev is paused and work resumes only when the
lead restarts it. Long-term language, safety, concurrency, standard-library,
cross-platform and performance goals remain P2. The strict self-hosting
definition and the remaining-boundary inventory are in
[SELFHOST_CLOSURE.zh-CN.md](SELFHOST_CLOSURE.zh-CN.md) (Chinese).

Measured facts at `6d0c60b`:

| Fact | Value |
|---|---|
| C/C++ tracked files | **0**; the `runtime/` directory is deleted; `tools/gen-shim-decls.ps1` is deleted; C runtime exports remain **0** |
| LLVM-C bridge | `compiler/src/llvm_shim.vel`: 3,562 lines of hand-written Vela with **131 `unsafe extern c def` LLVM-C entries**; pointers/handles cross the boundary as `int` under the Windows x64 C ABI (an int-pointer bridge). This is explicit **FFI debt**, not a mature FFI design |
| Compiler structure | `compiler/src` is still **13 flat `.vel` files** (~44k lines including the 3,562-line shim), with **0 `import`** and **0 `pub`**; `tools/link-compiler.vel` concatenates them into one source (task-36 target) |
| Build/test/check tools | Vela: `tools/build.vel` 650 lines, `tools/check-repository.vel` 389 lines, `tests/run_tests.vel` 892 lines; also `tools/link-compiler.vel` 178 lines and `tools/vela-pkg.vel` 2,490 lines |
| PowerShell remaining | Four required stage0/wrapper scripts plus one optional downloader: `tools/build.ps1` 52 lines (stage0 launcher), `tools/seed.ps1` 38 (gzip codec), `tests/run.ps1` 26, `tools/check-repository.ps1` 37; optional `tools/fetch-llvm.ps1` 193 lines |
| Toolchain boundary | No `cl.exe`/`vcvars` in the build or link path; MSVC/UCRT library directories are still required as link inputs (`libcmt.lib` etc.); `benches/run_bench.vel` still has its own `find_vcvars` (not on the build path) |
| External ABI | LLVM 23.1.1 (`LLVM-C.dll`, `LLVM-C.lib`, `lld-link`, headers) and the Windows x64 ABI remain external; `library/std/src` still has **48 scattered `unsafe extern c def`** declarations in five modules (net 18, mem 16, sync 9, thread 3, fs 2) |
| IR fixpoint | **51,019,172 bytes identical** |
| Full suite | **460 passed / 0 failed** (460 checks, 868 captures, including `selfhost_fixpoint`) |
| Seed | `compiler/bootstrap/vela-seed.exe.gz`: **2,551,645 bytes**, SHA-256 `307392C43F6502B34CC6A85C3417C8618E5FFE11FF6340F5CCDAFB7049012D16`; inflated `build/vela.exe`: **7,907,328 bytes**, SHA-256 `B34B2A14F39F4DB718824A1BFFA43FC9A6851BF95A452D1DD9400AB908E2F12A`; single tracked binary, deterministic gzip codec + `/brepro`, `-RegenerateSeed` verified reproducible (`compiler/bootstrap/README.md`); still a precompiled stage0 |
| Directory layout | Rust-style structure: repository `benches/` (renamed from `benchmarks/`), `compiler/`, `library/std/src/`, `examples/`, `tests/`, `tools/`, `docs/`; `vela new` scaffolds `src/`, `tests/`, `examples/`, `benches/`; Vela keeps its own package manager (`vela-pkg`, `vela.pkg`, `vela.lock`, `[dependency.<name>]`); workspace fixtures still use `packages/` (listed explicitly in `members`) |
| Benchmarks | `benches/` holds only Vela benchmark sources and historical raw results under `benches/results/`; C++ comparison sources and old benchmark `.ps1` scripts were removed earlier |
| Repository gate | `checkrepo` ok; **1013 tracked files** |

Residual debt that remains open (not cleared, not hidden):

- **FFI design**: 131 LLVM-C externs in `compiler/src/llvm_shim.vel` plus 48
  scattered standard-library externs; the x64 int-pointer bridge, explicit shim
  state handle and lack of a portable ABI layer are not a mature FFI/OS design.
  The target is `sys/pal` + `llvm-sys` (task-36).
- **PowerShell stage0**: build/test/check logic is in Vela, but
  `build.ps1`/`seed.ps1`/`run.ps1`/`check-repository.ps1` are still required
  to start on a clean checkout; `seed.ps1` is the canonical gzip codec because
  Vela has no gzip primitive. `fetch-llvm.ps1` is an optional downloader.
- **MSVC/UCRT library directories** are still required as link inputs;
  `benches/run_bench.vel` still has its own `find_vcvars` outside the build path.
- **Precompiled seed stage0**: single, documented and reproducible, but still a
  prebuilt binary that cold-starts the compiler.
- **Cross-platform / ABI**: the OS layer and LLVM-C bridge are Windows x64 only.
- **Compiler architecture**: 13 flat files, 0 `import`, 0 `pub`, concatenated by
  `link-compiler.vel`; the root repository still has no `vela.pkg` manifest
  (packages use the Vela package manager).
- **P2 language/runtime gaps**: safe references/lifetimes, async methods,
  Send/Sync, M:N scheduling, standard-library breadth, cross-platform support
  and performance/compile-speed measurement.

Current work order (2026-12-28):

- **Completed/merged**: task-32 shim-dev (`6dee340`), task-33 bootstrap-dev
  (`6d0c60b`), task-34 layout-dev (`db1ea07`), task-35 docs-dev (merged).
- **Next / ready, not started until the lead resumes arch-dev**: task-36
  compiler architecture refactor and FFI/OS boundary redesign.
- **Paused**: task-25 safe `&T`/`&mut T` references and lifetimes (ref2-dev).
- **Backlog**: task-19 compile speed; task-15 builtin/diagnostic/syntax.

## 1. Owner targets

| Target | Meaning | Current status |
|---|---|---|
| Python-like ease | Simple, readable, familiar convenience: `async/await`, string interpolation/concatenation, `print`, `for`, imports, destructuring, minimal ceremony; new features do not expose compiler internals. | A design requirement, not a benchmark. Keep the convenient surface; rework implementation. |
| Runtime faster than C++ | On declared workloads, machine and optimisation level, Vela native code beats equivalent C++. Report ties/losses and variance. | **Measured 2026-12-25 (`c373a46`), no superiority claim.** With LLVM `default<O2>` enabled, Vela is ~2.08× faster than its `691819c` self on matmul but still ~15% slower than MSVC `/O2` C++ serial; sieve is at parity with unchecked C++. The C++ comparison sources were removed earlier; a fresh matched rerun is required before any current-tree claim. Raw data and limits: [baseline](PERFORMANCE_SAFETY_BASELINE.md) and `benches/results/`. |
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
- Raw results live beside the benchmarks (`benches/results/`) or in dated reports.
  Documents link raw data; they do not substitute prose for measurement.

## 3. Milestones

### P0 — Complete self-hosting closure (completed, merged at `6d0c60b`)

**Achieved under the definition in [SELFHOST_CLOSURE.zh-CN.md](SELFHOST_CLOSURE.zh-CN.md):**
the compiler, runtime semantics and standard library come from Vela source or
Vela-compiler-generated code; bootstrap/build/test/check logic is Vela; there
are no C/C++ tracked sources; `runtime/` is deleted; the LLVM-C bridge is
hand-written Vela; the single tracked bootstrap binary is documented and
reproducible; PowerShell is reduced to a minimal stage0 launcher, gzip codec
and thin forwarders. This does **not** mean there is no external ABI, no seed
and no scripts — see the residual debt in section 0 and in SELFHOST_CLOSURE.

Landed items:

- **P0.1 LLVM-C shim → Vela (task-32, completed/merged at `6dee340`)**:
  `runtime/vela_llvm_shim.c/.h` (3,925 lines, 102 declarations) were deleted,
  along with the `runtime/` directory and `tools/gen-shim-decls.ps1`.
  `compiler/src/llvm_shim.vel` (3,562 lines, 131 `unsafe extern c def` LLVM-C
  entries) now owns the bridge, handle table, validation and buffers. The
  x64 int-pointer bridge is honest FFI debt.
- **P0.2 Vela-native bootstrap/build/test/check (task-33, completed/merged at
  `6d0c60b`)**: `tools/build.vel`, `tools/check-repository.vel` and
  `tests/run_tests.vel` own build, fixpoint, seed repack, test and hygiene
  logic. PowerShell remains only as stage0/wrappers and the gzip codec (52/38/
  26/37 lines) plus optional `tools/fetch-llvm.ps1` (193 lines). No
  `cl.exe`/`vcvars` in the build/link path; MSVC/UCRT library directories are
  still link inputs.
- **P0.3 Minimal, reproducible seed (task-33, completed)**: one tracked binary,
  2,551,645 bytes, SHA-256
  `307392C43F6502B34CC6A85C3417C8618E5FFE11FF6340F5CCDAFB7049012D16`;
  inflated 7,907,328 bytes, SHA-256
  `B34B2A14F39F4DB718824A1BFFA43FC9A6851BF95A452D1DD9400AB908E2F12A`.
  The canonical gzip codec (`tools/seed.ps1`), `/brepro` linking and
  `-RegenerateSeed` are documented in `compiler/bootstrap/README.md`.
- **P0.4 Docs and gates (task-35, completed)**: this roadmap, SELFHOST_CLOSURE
  and FEATURE_GAP_MATRIX record the final facts and the residual boundary.

P0 exit gates at `6d0c60b`: C/C++ tracked files = 0; `runtime/` deleted; C
runtime exports = 0; build fixpoint **51,019,172 bytes identical**; full suite
**460 passed / 0 failed (460 checks, 868 captures)**; `checkrepo` ok with
**1013 tracked files**; seed hashes recorded. Residual debt (FFI design,
PowerShell stage0 codec, MSVC/UCRT library directories, precompiled seed,
cross-platform/LLVM-C ABI, compiler architecture) is listed in section 0 and in
SELFHOST_CLOSURE.

### P1 — Rust-style project/package directory structure (completed, merged)

**Achieved (task-34, merged at `db1ea07`, final `6d0c60b`):**

- Repository top-level `benchmarks/` was renamed to `benches/`; `benches/`
  contains only Vela benchmark sources and `benches/results/`.
- `vela new` scaffolds the standard `src/`, `tests/`, `examples/`, `benches/`
  directories; package targets, fixtures, manifest/golden data and path
  references were updated by layout-dev; PACKAGES/README/ARCHITECTURE were
  synced.
- Vela keeps its own package manager and manifest: `vela-pkg`, `vela.pkg`,
  `vela.lock`, `[dependency.<name>]`. This is directory-structure alignment,
  not a clone of another language's package format. Workspace fixtures still
  use `packages/` (members are explicit); the root repository still has no
  `vela.pkg` manifest and links the compiler with `tools/link-compiler.vel`
  (task-36 scope).

### Next — task-36 compiler architecture refactor and FFI/OS boundary redesign (ready; not started)

**State:** ready; **not started** until the lead resumes arch-dev.

- **Compiler architecture**: `compiler/src` is still 13 flat `.vel` files
  (~44k lines including the 3,562-line shim), with 0 `import` and 0 `pub`;
  `tools/link-compiler.vel` concatenates them into a single source file.
  Refactor toward real file modules, explicit imports and visibility, split
  compiler components and the LLVM-C bridge, and reduce shared global tables
  and concatenation.
- **FFI/OS boundary**: 131 `unsafe extern c def` LLVM-C entries in
  `compiler/src/llvm_shim.vel` plus 48 scattered standard-library externs
  (net 18, mem 16, sync 9, thread 3, fs 2); the x64 int-pointer bridge is not
  a portable ABI layer. Target `sys/pal` + `llvm-sys` with a designed
  capability/handle boundary; move OS calls behind PAL rather than scattered
  externs.
- **Related residual debt**: PowerShell stage0 wrappers and gzip codec,
  MSVC/UCRT library directories, precompiled seed stage0, and cross-platform/
  LLVM-C ABI. These remain open until a later task removes or redesigns them.
- **Acceptance** is to be defined by the lead/arch-dev when work starts; it
  must at least keep the existing fixpoint, 460/0 suite and checkrepo green,
  and report the final module structure, extern inventory and remaining
  non-Vela dependencies honestly.

### P2 — Language, runtime, safety and evidence (after task-36/lead scheduling)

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
  and CI; only the unavoidable OS ABI remains isolated. This includes a
  cross-platform LLVM-C ABI layer and no longer compiling in the Windows x64
  int-pointer contract.

#### P2.6 Performance, compile speed and evidence

- Runtime benchmarks vs C++ on declared workloads, machine and optimisation
  level; report ties/losses/variance. C++ counterparts were removed earlier;
  restore or add matched counterparts under `benches/` before claiming a
  current-tree result.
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
- Treating the precompiled seed stage0, PowerShell stage0 wrappers/gzip codec,
  MSVC/UCRT library directories or the x64 int-pointer LLVM-C bridge as
  cleared or mature before they are redesigned.
