# Vela roadmap and measurement targets

Vela is a new language and does not owe compatibility to its 0.1 prototype. It
should be **simple and pleasant like Python**, while competing on native
performance, concurrency, safety and compiler speed. This roadmap replaces
historical plans and session logs; it distinguishes the measured baseline,
completed milestones, next work and targets. Nothing planned is reported as
done.

## 0. Current status and measured baseline (main `2d84e00`, 2026-12-29)

What merged at `2d84e00`:

- **P0 complete self-hosting closure** (task-32, task-33) and the **P1 Rust-style
  project/package directory structure** (task-34); task-35 completed the docs.
- **task-37 stdlib sys/PAL convergence** (`765ebc9`): all **47 `unsafe extern c def`**
  declarations of `library/std/src` now live in `sys/windows.vel`; the `net`/`mem`/
  `sync`/`thread`/`fs` business modules have 0 externs and no `unsafe`. `std.sys`
  is a safe typed facade, but it is still a std module, Windows-only, and not a
  standalone `vela.pkg` package.
- **task-36 Phase 1–3b** (Phase 1/2/3a in `592cf6a`; Phase 3b's checker/interpreter/
  parser/llvm_shim module splits, import/pub precision pass, dbg lookup fix,
  checker type-consistency fixes and vela-pkg array-buffer 128→512 fix are in
  `2d84e00`): the compiler is no longer 13 flat concatenated files but a
  `compiler/vela.pkg` **8-package workspace** (`core`, `lexer`, `syntax`, `sema`,
  `interp`, `llvm_shim`, `llvm_backend`, `driver`; **38 modules**, real
  file=module/import/pub); `tools/link-compiler.vel` is deleted. The checker fixes
  stop `int` from impersonating a typed handle, make async calls return `Future`,
  accept `*mut T → *const T` arguments, and preserve extern diagnostics; new
  negative tests `call_arg_int_for_handle` and `handle_value_to_int` were added.

**task-36 is still in_progress and must not be reported as complete.** Remaining:
five >2,000-line modules (`interp_exec` 2,202, `lower_expr` 2,163, `generics`
2,125, `parse_grammar` 2,072, `resolver` 2,022; checkrepo transitional allowances:
`lower_expr`/`interp_exec` 2,300, `parse_grammar`/`generics` 2,200, `resolver`
2,100); three strongly connected clusters need their call shape refactored first;
heavy shared VM/tables/global state; import/pub is still a lexical-level
approximation; `VM`/`Ctx`/`LG` fields are all `pub` and there is no
`pub(package)`; the compiler `llvm_shim` still uses the x64 `int` pointer ABI
(typed `llvm-sys` not done); no incremental/parallel compilation; std/tools
packaging and the root workspace are not done.

Measured facts at `2d84e00`:

| Fact | Value |
|---|---|
| C/C++ tracked files | **0**; `runtime/` deleted; C runtime exports **0**; ignored 0; `vela-team-arch` worktree/branch deleted |
| LLVM-C bridge | Two packages: `compiler/pkgs/llvm_sys` (new, zero dependencies) — 12 opaque handle types + **125 private `unsafe extern c def`** declarations (checked item by item against the LLVM 23.1.1 headers; the old 130/123 counts were wrong) + 125 typed `pub unsafe def llvm_c_*` wrappers, with handles/pointers/C strings/out params all typed (`*mut T`/`*const T`/`*const u8`/`*mut u8`/`*mut *mut T`); the 7 `vela_*` raw-memory helpers live apart in `vela_mem.vel`; `compiler/pkgs/llvm_shim` (depends on `llvm_sys`): `llvm_shim.vel` + `shim_helpers.vel` are 92 `unsafe def vshim_*` (87 `pub`), and `abi_bridge.vel` is the ONE int-handle <-> typed-handle conversion layer (`ptr_from_int`/`ptr_to_int` only there); the driver has one private `_exit` extern; `llvm_shim`/`llvm_backend` have 0 raw externs and `llvm_backend` does not depend on `llvm_sys`. **Remaining FFI debt**: `llvm_shim`'s internal int handle table/state block, `abi_bridge.vel`, the 7 `vela_mem_*`, and `std.sys`'s 47 externs still use the x64 int-pointer ABI (I-06/I-07 complete items open) |
| Compiler structure | `compiler/vela.pkg` workspace: **9 packages, 40 library modules** (42 `.vel` including 2 bin roots; ~45.5k lines); real file=module, default private + explicit `pub`, `from ... import ...`; acyclic package DAG (`core`/`lexer`/`llvm_sys` leaves, `llvm_backend` depends only on `core`+`llvm_shim`, `llvm_shim` depends on `llvm_sys`, only `driver` depends on all stages); `compiler/vela.lock` committed (9 packages); `tools/link-compiler.vel` and `build/compiler.vel` deleted; import/pub sets are still generated from identifier occurrences (too wide); non-`pub` `unsafe extern c def` declarations are module-private in multi-file programs (`name$<file>`, the back end strips the suffix when emitting the symbol) |
| Build/test/check tools | Vela: `tools/build.vel` 668 lines, `tools/check-repository.vel` 438 lines (incl. module line ratchet), `tests/run_tests.vel` 932 lines, `tools/vela-pkg.vel` 2,490 lines |
| PowerShell remaining | Four required scripts plus one optional downloader: `tools/build.ps1` 52 lines (stage0 launcher), `tools/seed.ps1` 38 (gzip codec), `tests/run.ps1` 26, `tools/check-repository.ps1` 37; optional `tools/fetch-llvm.ps1` 193 lines |
| Toolchain boundary | No `cl.exe`/`vcvars` in the build or link path; MSVC/UCRT library directories are still required as link inputs (`libcmt.lib` etc.); `benches/run_bench.vel` still has its own `find_vcvars` (not on the build path) |
| External ABI | LLVM 23.1.1 (`LLVM-C.dll`, `LLVM-C.lib`, `lld-link`, headers) and the Windows x64 ABI remain external; the **47 `unsafe extern c def`** of `library/std/src` (mem 15, net 18, sync 9, thread 3, fs 2) all live in `sys/windows.vel`; `std.sys` is a safe typed PAL facade (still a std module, not a standalone `vela.pkg`, Windows-only, capability is lexical `unsafe` + manual contract); `std.mem` remains the raw-address bottom layer; `std.sync`'s channel handle is still an `int` heap token and `Mutex`/`Condvar` are Copy typed handles with public `to_word`/`from_word` (unsafe, task-38); `std.thread` still has only a `(int) -> None` single-word entry and typed handles cannot cross threads (task-38) |
| IR fixpoint | **52,067,667 bytes identical** (measured by the full merged `team/llvm-abi` build; the old 51,378,068 was the 2d84e00 number) |
| Full suite | **462 passed / 0 failed** (462 checks, 870 captures, including `selfhost_fixpoint`) |
| Seed | `compiler/bootstrap/vela-seed.exe.gz`: **2,564,457 bytes**, SHA-256 `397823F3CD84DCCE877DAA82BAEA6C0D1F34AA5D64D08DB85CBCDF3BD72AE502`; inflated `build/vela.exe`: **7,933,440 bytes**, SHA-256 `CF9F1F5C95154726B78658EAEB11BF7018CF95FD8D5F508873B7563A2FEB27ED`; repacked from the verified stage2 through the canonical codec, inflate round-trip hash matches and a second pack is byte-identical; single tracked binary; still a precompiled stage0 |
| Directory layout | Rust-style structure: repository `benches/` (renamed from `benchmarks/`), `compiler/`, `library/std/src/`, `examples/`, `tests/`, `tools/`, `docs/`; `vela new` scaffolds `src/`, `tests/`, `examples/`, `benches/`; Vela keeps its own package manager (`vela-pkg`, `vela.pkg`, `vela.lock`, `[dependency.<name>]`); workspace fixtures still use `packages/` (listed explicitly in `members`) |
| Benchmarks | `benches/` holds only Vela benchmark sources and historical raw results under `benches/results/`; C++ comparison sources and old benchmark `.ps1` scripts were removed earlier |
| Repository gate | `checkrepo` ok; **1,056 tracked files**; C/C++ tracked files 0; ignored 0 |

Residual debt that remains open (not cleared, not hidden):

- **FFI design**: the compiler's 130 externs in `llvm_c.vel` (123 LLVM-C + 7
  `vela_*`) plus the driver's `_exit`, the x64 int-pointer bridge, the explicit
  shim state handle, and the lack of typed capability wrappers or a portable ABI
  layer are not a mature FFI/OS design; typed `llvm-sys` is not done. The 47
  stdlib externs are converged into `std.sys`/`sys/windows.vel`, but `std.sys` is
  still a std module, Windows-only, with capability still lexical `unsafe`.
- **Full memory/pointer model (task-25, paused and unfinished)**: no safe
  `&T`/`&mut T`, lifetimes/NLL, `Drop`/partial moves; typed raw pointers accept
  scalar pointees only, have no provenance, and out-of-bounds/dangling/double-free
  are still undetected UB; safe `std.mem` still exposes raw `int` addresses;
  array/`str`/`bytes` slice views are missing (only `str`'s `s[a:b]`/`s[a:]`).
  Until task-25 is done, do not claim Vela is safer than Rust or production-ready.
- **Concurrency pseudo-safety (task-38)**: `std.sync`'s channel is still an `int`
  token; `Mutex`/`Condvar` are Copy typed handles with public
  `to_word`/`from_word` (manual cross-thread contract, unsafe); `std.thread` still
  has only a `(int) -> None` single-word entry, and typed handles cannot cross
  threads; no RAII/Send-Sync/generic channel/typed thread spawn.
- **Memory behaviour and stdlib audit (task-39)**: `std.encoding.base64_encode`
  concatenates with `f`-strings in O(n²); Vela concat malloc is not freed, so a
  100KB input can grow to ~9GB (has caused an out-of-memory hang); the stdlib
  linear-build audit is not done.
- **Language design baseline (task-40)**: macros, annotations, metaprogramming,
  conditional compilation, `import *`, re-export, `pub(crate)`, module interfaces,
  full generic/trait forms, slices, etc. have no complete design baseline yet.
- **Build/test speed (task-19)**: full build ~5.5min, full tests ~10min;
  the `-Dev` single-generation dev fast path was added to `tools/build.vel` (seed
  inflate → build package tool → check compiler workspace → one self-compile →
  promote `build/vela.exe`; skips stage2 IR, LLVM IR fixpoint, seed repack and
  package-build smoke; measured 163s, compiler produces a byte-identical binary
  to the verified `2d84e00` stage2, SHA-256 `CF9F1F5C...`; **not an acceptance
  gate** — acceptance still requires the full build+fixpoint+seed+tests);
  `-TestOnly -Fast -Filter` targeted runs are 4.5–17.3s; full tests are still
  slow, parallel tests/caching pending; the 100× rustc target is untested and unmet.
- **task-15 backlog**: builtin cleanup, error/diagnostic unification, syntax completion.
- **Compiler architecture (task-36, in_progress)**: 5 >2k-line modules and the
  three SCC clusters, heavy shared VM/tables/global state, lexical import/pub
  approximation, all `VM`/`Ctx`/`LG` fields `pub`, no `pub(package)`, std/tools
  packaging and root workspace, incremental/parallel compilation.
- **PowerShell stage0**: build/test/check logic is in Vela, but
  `build.ps1`/`seed.ps1`/`run.ps1`/`check-repository.ps1` are still required
  to start on a clean checkout; `seed.ps1` is the canonical gzip codec because
  Vela has no gzip primitive. `fetch-llvm.ps1` is an optional downloader.
- **MSVC/UCRT library directories** are still required as link inputs;
  `benches/run_bench.vel` still has its own `find_vcvars` outside the build path.
- **Precompiled seed stage0**: single, documented and reproducible, but still a
  prebuilt binary that cold-starts the compiler.
- **Cross-platform / ABI**: the OS layer and LLVM-C bridge are Windows x64 only.
- **P2 language/runtime gaps**: async methods, async lambda, Send/Sync, M:N
  scheduling, standard-library breadth, cross-platform support and
  performance/compile-speed measurement.

Current work order (2026-12-29):

- **Completed/merged**: P0/P1 (task-32/33/34/35), task-37 (`765ebc9`), task-36
  Phase 1–3b (`592cf6a`, `2d84e00`); docs sync completed (this commit).
- **Next, in order**: llvm-sys typed ABI (the compiler `llvm_shim` still uses the
  x64 int pointer ABI) → task-25 full memory model (safe `&T`/`&mut T`,
  lifetimes/NLL, `Drop`/partial moves; complete typed raw pointers; array/`str`/
  `bytes` slice views; close `std.mem` raw addresses; currently paused and
  unfinished) → task-38 `std.sync`/`std.thread` rework (RAII/Send-Sync/generic
  channel/typed thread spawn) → task-39 memory behaviour/base64 O(n²)/stdlib
  linear-build audit → task-40 complete language design baseline (macros,
  annotations, metaprogramming, conditional compilation, `import *`, re-export,
  `pub(crate)`, module interfaces, full generic/trait forms, slices, etc.) →
  task-19 build/test speedup (`-Dev` fast path added: 163s vs full ~5.5min, not
  an acceptance gate; full tests still slow, parallel tests/caching pending;
  100× untested/unmet) → task-15 builtin/diagnostic/syntax backlog.
- **Ongoing**: task-36 remains **in_progress**; its remaining large modules/SCC
  refactors, shared VM/tables/global state, import/pub precision and
  `pub(package)`, std/tools packaging and root workspace, and incremental/
  parallel compilation proceed per the lead's schedule.

## 1. Owner targets

| Target | Meaning | Current status |
|---|---|---|
| Python-like ease | Simple, readable, familiar convenience: `async/await`, string interpolation/concatenation, `print`, `for`, imports, destructuring, minimal ceremony; new features do not expose compiler internals. | A design requirement, not a benchmark. Keep the convenient surface; rework implementation. |
| Runtime faster than C++ | On declared workloads, machine and optimisation level, Vela native code beats equivalent C++. Report ties/losses and variance. | **Measured 2026-12-25 (`c373a46`), no superiority claim.** With LLVM `default<O2>` enabled, Vela is ~2.08× faster than its `691819c` self on matmul but still ~15% slower than MSVC `/O2` C++ serial; sieve is at parity with unchecked C++. The C++ comparison sources were removed earlier; a fresh matched rerun is required before any current-tree claim. Raw data and limits: [baseline](PERFORMANCE_SAFETY_BASELINE.md) and `benches/results/`. |
| Safety at least comparable to Rust | Safe Vela has no memory unsafety or silent UB: checked indexing/overflow/conversion, no null/raw addresses in safe code, no use-after-free, audited FFI. | **Target, not certified.** Bounds/overflow/narrowing tests pass and an ownership/move slice is merged, but safe `&T`/`&mut T` references, lifetimes/NLL and `Drop`/partial moves are absent (task-25 paused, unfinished); typed raw pointers accept scalar pointees only, carry no provenance, and out-of-bounds/dangling/double-free are still undetected UB; safe `std.mem` still exposes raw `int` addresses; array/`str`/`bytes` slice views are missing (only `str`'s `s[a:b]`/`s[a:]`); `std.sync`'s `Mutex`/`Condvar` are Copy typed handles with public `to_word`/`from_word` and the channel is still an `int` token (task-38); `std.thread` has only a `(int) -> None` single-word entry (task-38). Until task-25/38 are done, do not claim Vela is safer than Rust or production-ready. Measured limits: [baseline](PERFORMANCE_SAFETY_BASELINE.md). |
| High concurrency, low latency, low footprint | Many async tasks/connections over few OS threads; low p50/p99 tail latency, small per-task and idle memory. | **Target, not measured.** Current async is single-thread cooperative FIFO (typed Future/Promise, cancel, TaskGroup); `std.thread` has real OS threads but only a `(int) -> None` single-word entry and typed handles cannot cross threads; no Send/Sync or M:N scheduling, and tail-latency/footprint measurements are not done (task-38). |
| Compile speed 100× faster than Rust | On matched source, toolchain and workload, Vela compilation wall time is 100× lower than rustc. | **Aspirational target; no matched rustc baseline yet, untested and unmet.** Full build ~5.5min, full tests ~10min; the `-Dev` single-generation dev fast path was added (163s; skips stage2 IR/fixpoint/seed repack/package-build smoke; binary byte-identical to the `2d84e00` stage2; **not an acceptance gate**); `-TestOnly -Fast -Filter` targeted runs are 4.5–17.3s. Full tests are still slow and parallel tests/caching are pending (task-19). Report the real ratio if smaller. |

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

### P0 — Complete self-hosting closure (completed, merged at `6d0c60b`; historical baseline below, current data in section 0)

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
  use `packages/` (members are explicit). (Historical: at `6d0c60b` the root
  repository still had no `vela.pkg` manifest and linked the compiler with
  `tools/link-compiler.vel`; task-36 Phase 1/2 replaced that with the 8-package
  `compiler/vela.pkg` workspace, see section 0.)

### Merged — task-37 and task-36 Phase 1–3b (task-36 as a whole still in_progress)

**State:** task-37 merged in `765ebc9`; task-36 Phase 1/2/3a in `592cf6a`,
Phase 3b + checker type-consistency fixes + vela-pkg array-buffer fix merged in
`2d84e00`. task-36 is still **in_progress** and must not be marked complete;
remaining work and next steps are in section 0, compiler evidence in
[COMPILER_ARCHITECTURE.zh-CN.md](COMPILER_ARCHITECTURE.zh-CN.md).

- **Compiler architecture delivered** (at that point in time): 8 packages / 38 modules under
  `compiler/pkgs`, real file=module/import/pub, acyclic package DAG; after the
  `team/llvm-abi` slice there are 9 packages / 40 library modules (new
  `llvm_sys`), see section 0;
  `tools/link-compiler.vel` and `build/compiler.vel` deleted; `llvm_backend`
  (11 modules), `sema` (6), `interp` (4), `syntax` (3), `llvm_shim` (3),
  `driver` (4), `core` (5), `lexer` (2); checkrepo has a `compiler/pkgs` layout
  gate and module line ratchet.
- **Still open**: the five >2,000-line modules `interp_exec` (2,202), `lower_expr`
  (2,163), `generics` (2,125), `parse_grammar` (2,072), `resolver` (2,022) and
  call-shape refactoring of the three SCC clusters; shared VM/tables/global
  state; lexical-level import/pub approximation; all `VM`/`Ctx`/`LG` fields
  `pub` with no `pub(package)`; std/tools packaging and root workspace;
  incremental/parallel compilation.
- **FFI/OS boundary**: the compiler's 130 externs in `llvm_c.vel` (123 LLVM-C +
  7 `vela_*`) plus the driver's `_exit` remain an x64 int-pointer bridge (typed
  `llvm-sys` not done); std's 47 externs are converged into
  `std.sys`/`sys/windows.vel` (safe typed facade, 0 externs in business modules),
  but `std.sys` is still a std module, Windows-only, capability is lexical
  `unsafe` + manual contract; `std.mem` remains raw-address bottom; `std.sync`'s
  channel is still an `int` token and `Mutex`/`Condvar` are Copy typed handles
  with public `to_word`/`from_word` (unsafe, task-38); `std.thread` has only a
  `(int) -> None` single-word entry (task-38).
- **Related residual debt**: PowerShell stage0 wrappers and gzip codec,
  MSVC/UCRT library directories, precompiled seed stage0, and cross-platform/
  LLVM-C ABI. These remain open until a later task removes or redesigns them.

### P2 — Language, runtime, safety and evidence (task-36 remainder and later scheduling)

#### P2.1 Language 0.2 specification and frontend

- **task-40: produce a complete language design baseline (docs) first**: macros,
  annotations, metaprogramming, conditional compilation, `import *`, re-export,
  `pub(crate)`, module interfaces, full generic/trait forms, slices, etc. have
  no complete baseline yet; write the baseline before implementing.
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
  true non-null references. Raw pointers are not safe references. Complete typed
  raw pointers with provenance/bounds checks (currently scalar pointees only, no
  provenance, out-of-bounds/dangling/double-free are still undetected UB); add
  slice views for arrays/`str`/`bytes` (currently only `str`'s `s[a:b]`/
  `s[a:]`); close `std.mem`'s raw `int`-address bottom API behind the safe boundary.
- Harden the FFI boundary: capability values/handles and their lifetimes,
  module-level policy, unsafe methods, typed pointer ABI; reduce `mem`/`extern c`
  escape hatches from safe code.

#### P2.3 Async and concurrency

- Complete async methods, `async lambda`, arrays/fields of Future, cancellation
  timeouts/reason classification, task-local cancellation, group result streams,
  cancellation points in blocking calls, long-running record reclamation/GC.
- task-38: rework `std.sync`/`std.thread` — RAII/scoped handles, static
  Send/Sync, generic channels, typed thread spawn; remove the pseudo-safe plane
  of public `Mutex`/`Condvar` `to_word`/`from_word`, stop passing only an `int`
  channel token, and let typed handles cross threads.
- Static Send/Sync and a typed M:N runtime with cancellation, timeouts, task
  groups, channels and backpressure; measure low footprint and tail latency and
  verify cancellation/shutdown.

#### P2.4 Runtime and standard library

- Unicode `str`, owning `String`/builder, typed interpolation and formatting,
  `io.Writer`; `Result`/`?`; migrate compiler and std first.
- Mature stdlib: hashed Map/Set/Deque/Heap, file metadata/async IO, JSON/HTTP/TLS,
  timezone, logging, test framework, random, compression, unified error model;
  see STD_AUDIT, TEXT_FMT_IO and OWNED_TEXT_COLLECTIONS_FILEIO.
- task-39: fix `std.encoding.base64_encode`'s O(n²) `f`-string concatenation;
  audit Vela concat malloc non-release (100KB→~9GB memory growth); do a stdlib
  linear-build audit.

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
  real architecture work (task-19: the `-Dev` single-generation dev fast path was
  added — 163s vs full ~5.5min, skipping stage2 IR/fixpoint/seed repack and
  package-build smoke, binary byte-identical to the verified `2d84e00` stage2,
  **not an acceptance gate**; full tests are still slow; parallel tests/caching,
  incremental module/front-end cache, parallel lowering where safe, avoiding O2
  on cold debug/test builds where appropriate, removing duplicate work, faster
  IR pipeline, caching stdlib/type info are pending). The 100× target is
  aspirational, untested and unmet; report the real ratio if smaller.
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
- Claiming Vela is safer than Rust, has a mature concurrency model or is
  production-ready before task-25/task-38 complete; calling the 8-package
  workspace the final architecture; or treating `-Dev` as an acceptance gate.
