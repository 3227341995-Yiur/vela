# Vela roadmap and measurement targets

Vela is a new language and does not owe compatibility to its 0.1 prototype. It
should be **simple and pleasant like Python**, while competing on native
performance, concurrency, safety and compiler speed. This roadmap replaces
historical plans and session logs; it distinguishes the measured baseline,
completed milestones, next work and targets. Nothing planned is reported as
done.

## 0. Current status and measured baseline (main `c79dbc7`, 2026-12-30, pushed)

What merged at `2d84e00` (2026-12-29, kept as historical baseline):

- **P0 complete self-hosting closure** (task-32, task-33) and the **P1 Rust-style
  project/package directory structure** (task-34); task-35 completed the docs.
- **task-37 stdlib sys/PAL convergence** (`765ebc9`): all **47 `unsafe extern c def`**
  declarations of `library/std/src` live in `sys/windows.vel`; the `net`/`mem`/
  `sync`/`thread`/`fs` business modules have 0 externs. `std.sys` is a typed PAL
  facade, but still a std module, Windows-only, not a standalone `vela.pkg`
  package. (After safety-api the "business modules have no unsafe" statement no
  longer holds; see below.)
- **task-36 Phase 1–3b** (Phase 1/2/3a in `592cf6a`; Phase 3b's checker/interpreter/
  parser/llvm_shim module splits, import/pub precision pass, dbg lookup fix,
  checker type-consistency fixes and vela-pkg array-buffer 128→512 fix are in
  `2d84e00`): the compiler is no longer 13 flat concatenated files but a
  `compiler/vela.pkg` workspace; `tools/link-compiler.vel` is deleted. The checker
  fixes stop `int` from impersonating a typed handle, make async calls return
  `Future`, accept `*mut T → *const T` arguments, and preserve extern diagnostics;
  new negative tests `call_arg_int_for_handle` and `handle_value_to_int` were added.

Merged after `2d84e00` (through `c79dbc7`):

- **llvm-abi** (`eba68d9`, incl. `143cc13`/`94ab5f2`): new independent leaf package
  `compiler/pkgs/llvm_sys` — 12 opaque handle empty structs + **125 private
  LLVM-C `unsafe extern c def`** (checked item by item against the LLVM 23.1.1
  headers; the old 130/123 counts were wrong) + 125 typed `pub unsafe def
  llvm_c_*` wrappers; the 7 `vela_*` raw-memory helpers live in
  `llvm_sys/src/vela_mem.vel` (`vela_mem_*`, still int addresses).
  `llvm_shim/src/llvm_c.vel` is deleted; `llvm_shim/src/abi_bridge.vel` is the ONE
  conversion layer between the shim's internal int handles/state block and typed
  handles (`ptr_from_int`/`ptr_to_int` only there; 125 `sh_llvm_c_*` forwarders +
  `sh_out_int`); `llvm_shim.vel` + `shim_helpers.vel` remain 92 `unsafe def
  vshim_*` (87 `pub`). `llvm_backend` does not directly depend on/import
  `llvm_sys` (DAG: `llvm_backend → llvm_shim → llvm_sys`); the driver has one
  private `_exit` raw extern; `llvm_shim`/`llvm_backend`/other packages have 0 raw
  externs. The language gained module-private `unsafe extern c def` in multi-file
  programs (`name$<file>`, the back end strips the suffix to restore the C symbol),
  C prototype naming and symbol restoration. The compiler is a **9-package DAG**:
  core, lexer, syntax, sema, interp, llvm_shim, llvm_sys, llvm_backend, driver.
  **Remaining FFI debt**: `llvm_shim`'s internal handle table/state block is still
  int, `abi_bridge.vel`, the 7 `vela_mem_*` still int addresses, `size_t` etc.
  still x64 int, no ownership/lifetime handle types, no 32-bit/non-Windows;
  I-06/I-07 complete items open.
- **ptr-model** (`c4d0c86`, incl. `c543a96`): the typed raw-pointer slice is
  complete for all pointees (bool/f32/struct/array/nested/function/generics),
  `addr_of` places, alloc/realloc/memcpy/alignment/cast and generic interaction;
  see [MEMORY_MODEL.zh-CN.md](MEMORY_MODEL.zh-CN.md). Still no provenance/bounds/
  UB detection; not a safe reference.
- **task-40 complete language design baseline** (`7a21b21`, `dc591de`):
  [LANGUAGE_DESIGN_BASELINE.zh-CN.md](LANGUAGE_DESIGN_BASELINE.zh-CN.md) records
  **11 domains / 241 mechanisms, P0 42 / P1 140 / P2 59, 19 proposals**; macros,
  annotations, cfg, const eval, `import *`, re-export, grouped imports,
  `pub(crate)`, module interfaces, prelude, full traits, slices etc. remain
  structural gaps (the baseline exists, the implementation does not).
- **task-39 first slice** (`2581dd1`, `5ae8a03`): encoding/str/path linearisation
  (base64/hex/percent/utf16/utf32, replace/upper/lower/repeat/pad_left,
  path.normalize); 8 KiB encoding peak **651.2 MB / 385ms → 2.68 MB / 17ms**; new
  100 KiB **42ms / 8.5MB**; old base64 100 KiB theoretical 8.89GB. Still open:
  runtime `ll_concat_into` malloc not released / arena reclamation, other std
  O(n log n) copying, allocation stats/limits/OOM, compiler-internal concat hotspots.
- **task-19 progress**: `-Dev` single-generation dev fast path; env
  `VELA_NO_OPT=1` with `-Dev`/`-TestOnly` skips O2 (dev only; unoptimised output
  never for acceptance; the unoptimised compiler stack-overflows on large
  sources, so test acceptance must use the normal O2 compiler); `-Shards N`
  parallel tests (`tests/run_tests.vel` args `<shard> <count>`, path-hash shards,
  fixpoint exclusively in the last shard, each shard has independent
  capture/summary/`.done`; `tools/build.vel` generates batches, launches in the
  background, waits and aggregates logs; `-UpdateDigests`/`-Filter` remain serial).
  `-Dev` measured 163s → 82s in several runs (also 97s O2 dev / 56s warm, etc.;
  conditions vary, do not pin one number); **6-shard full suite 546/0 (974
  captures) measured ~136–163s**; serial ~496s (measured at the old 487 suite; the
  current 546 has not been re-measured serially). No incremental compilation /
  stdlib cache / parallel compilation; 100× rustc untested and unmet.
- **safety-api first slice** (`7ea5821`, `1c98792`): `std.mem`
  `block/release/load_i64/store_i64/load_byte/store_byte/copy/fill` are `unsafe def`;
  the 8 matching `std.sys` `mem_*` are unsafe; `std.bytes` raw access
  `text_at/store_text/load_u8/store_u8/append_bytes` is unsafe and `Buffer` gains a
  private token to become move-only; `std.sync` `Channel` is an opaque typed handle
  (private int raw, no safe constructor/codec, invalid safely returns errors);
  `channel_to_word/from_word`, mutex/condvar codecs, `channel_free/mutex_free/
  condvar_free`, `mutex_unlock`, `condvar_wait`, `thread.join`, `net.shutdown` are
  `unsafe def`; `mutex_lock`/wake/`spawn`/`close_socket` remain safe. Unsafe
  internals still have no runtime bounds/dangling/double-free/data-race checks;
  RAII/Drop/guard, `Mutex<T>`+poisoning, Send/Sync, generic Sender/Receiver, typed
  thread spawn, M:N all remain **task-38 open**.
- **safe-refs first slice** (`c79dbc7`, `dc521bb`/`cf9094d`/`70208fd`): syntax/type
  `&T`/`&mut T`, `&place`/`&mut place`, `*r` reads, `*r = v`/`(*r).f = v`/
  `(*r)[i] = v` writes; function parameters may be references; conservative
  lexical borrow checking (shared borrows may coexist, mutable is exclusive,
  writing/moving/re-borrowing during a borrow is rejected; shared/mutable
  conflicts, `&mut` from a non-mut binding, writing through `&T`, moving out of a
  reference, returning references, reference fields/arrays/temporary borrows/
  closure captures/call-argument alias conflicts etc. are refused); `&T` is Copy,
  `&mut T` move-only; interpreter `interp_ref.vel` + LLVM paths agree; 5 run + 24
  refuse tests (`ref_*`). **Still missing**: NLL/last-use analysis, explicit
  lifetime parameters, returning references, reference fields/structs/enums/
  arrays/closures/globals, `&*r`/`&mut *r` reborrowing, rebinding, `*r += v`,
  method calls, references<->raw pointer/FFI conversions, Send/Sync/async
  references, Drop/partial moves, provenance/bounds/UB detection, array/`str`/
  `bytes` slice views (only str `s[a:b]`/`s[a:]`). Borrows are root-binding
  granular (`&mut s.a` conflicts with `&s.b`). **task-25 remains in_progress /
  incomplete**; do not claim memory safety or "safer than Rust".

**task-36 is still in_progress and must not be reported as complete.** Remaining:
five >2,000-line modules (`interp_exec` 2,300, `lower_expr` 2,296, `generics`
2,167, `parse_grammar` 2,109, `resolver` 2,058; checkrepo transitional allowances:
`lower_expr`/`interp_exec` 2,300, `parse_grammar`/`generics` 2,200, `resolver`
2,100); strongly connected clusters need their call shape refactored first;
heavy shared VM/tables/global state; import/pub is still a lexical-level
approximation; `VM`/`Ctx`/`LG` fields are all `pub` and there is no
`pub(package)`; the typed `llvm_sys` first slice is in, but `llvm_shim`'s internal
int handle table/state block, `abi_bridge.vel` and `vela_mem_*` int addresses are
remaining internal int bridges; no incremental/parallel compilation; std/tools
packaging and the root workspace are not done.

Measured facts at `c79dbc7`:

| Fact | Value |
|---|---|
| C/C++ tracked files | **0**; `runtime/` deleted; C runtime exports **0**; ignored 0 |
| LLVM-C bridge | Independent leaf package `compiler/pkgs/llvm_sys` (zero dependencies): 12 opaque handle empty structs + **125 private LLVM-C `unsafe extern c def`** (checked item by item against the LLVM 23.1.1 headers; the old 130/123 counts were wrong) + 125 typed `pub unsafe def llvm_c_*` wrappers (handles/pointers/C strings/out params all typed: `*mut T`/`*const T`/`*const u8`/`*mut u8`/`*mut *mut T`); the 7 `vela_*` raw-memory helpers are in `llvm_sys/src/vela_mem.vel` (`vela_mem_*`, still int addresses). `compiler/pkgs/llvm_shim` (depends on `llvm_sys`): `llvm_shim.vel` + `shim_helpers.vel` are 92 `unsafe def vshim_*` (87 `pub`); `abi_bridge.vel` is the ONE internal int-handle/state-block <-> typed-handle conversion layer (`ptr_from_int`/`ptr_to_int` only there); the driver has one private `_exit` extern; `llvm_backend` does not depend on `llvm_sys`. **Remaining FFI debt**: `llvm_shim`'s internal int handle table/state block, `abi_bridge.vel`, the 7 `vela_mem_*` int addresses, and `std.sys`'s 47 externs still use the x64 int-pointer ABI (I-06/I-07 complete items open) |
| Compiler structure | `compiler/vela.pkg` workspace: **9 packages, 40 library modules** (42 `.vel` including 2 bin roots; ~45.5k lines); real file=module, default private + explicit `pub`, `from ... import ...`; acyclic package DAG (`core`/`lexer`/`llvm_sys` leaves, `llvm_backend` depends only on `core`+`llvm_shim`, `llvm_shim` depends on `llvm_sys`, only `driver` depends on all stages); `compiler/vela.lock` committed (9 packages); `tools/link-compiler.vel` and `build/compiler.vel` deleted; import/pub sets are still generated from identifier occurrences (too wide); non-`pub` `unsafe extern c def` declarations are module-private in multi-file programs (`name$<file>`, the back end strips the suffix when emitting the symbol) |
| Build/test/check tools | Vela: `tools/build.vel` 870 lines, `tools/check-repository.vel` 524 lines (incl. module line ratchet), `tests/run_tests.vel` 994 lines, `tools/vela-pkg.vel` 2,490 lines |
| PowerShell remaining | Four required scripts plus one optional downloader: `tools/build.ps1` 52 lines (stage0 launcher), `tools/seed.ps1` 38 (gzip codec), `tests/run.ps1` 26, `tools/check-repository.ps1` 37; optional `tools/fetch-llvm.ps1` 193 lines |
| Toolchain boundary | No `cl.exe`/`vcvars` in the build or link path; MSVC/UCRT library directories are still required as link inputs (`libcmt.lib` etc.); `benches/run_bench.vel` still has its own `find_vcvars` (not on the build path) |
| External ABI | LLVM 23.1.1 (`LLVM-C.dll`, `LLVM-C.lib`, `lld-link`, headers) and the Windows x64 ABI remain external; the **47 `unsafe extern c def`** of `library/std/src` (mem 15, net 18, sync 9, thread 3, fs 2) all live in `sys/windows.vel`, business modules 0 extern; `std.sys` is a typed PAL facade (still a std module, not a standalone `vela.pkg`, Windows-only, capability is lexical `unsafe` + manual contract); after safety-api `std.mem` raw-address entry points are all `unsafe def`, `std.bytes` raw access is `unsafe def` and `Buffer` is move-only; `std.sync`'s `Channel` is an opaque typed handle (private raw, no safe codec), `Mutex`/`Condvar` remain Copy typed handles whose codecs are `unsafe def`; `std.thread` still has only a `(int) -> None` single-word entry, `join` is `unsafe def`, and typed handles cannot safely cross threads (task-38) |
| IR fixpoint | **54,242,435 bytes identical** (measured by the full `c79dbc7` merged-tree build; 52,067,667 was the llvm-abi number, 51,378,068 the 2d84e00 number) |
| Full suite | **546 passed / 0 failed** (546 checks, 974 captures, including `selfhost_fixpoint`; includes safe-refs' 5 run + 24 refuse) |
| Seed | `compiler/bootstrap/vela-seed.exe.gz`: **2,693,851 bytes**, SHA-256 `6E1EF7A5BFC45C3FDC0E32920F1D185AAE8CDF7E3D635FDD004C3291213CD5B6`; inflated `build/vela.exe`: **8,334,848 bytes**, SHA-256 `4E0F94881B4ED32CDFA59D74AB4D3CE306143696DAD111A70163F544AF162204`; repacked from the verified stage2 through the canonical codec, inflate/repack round-trip hash matches; single tracked binary; still a precompiled stage0 |
| Directory layout | Rust-style structure: repository `benches/` (renamed from `benchmarks/`), `compiler/`, `library/std/src/`, `examples/`, `tests/`, `tools/`, `docs/`; `vela new` scaffolds `src/`, `tests/`, `examples/`, `benches/`; Vela keeps its own package manager (`vela-pkg`, `vela.pkg`, `vela.lock`, `[dependency.<name>]`); workspace fixtures still use `packages/` (listed explicitly in `members`) |
| Benchmarks | `benches/` holds only Vela benchmark sources and historical raw results under `benches/results/`; C++ comparison sources and old benchmark `.ps1` scripts were removed earlier |
| Repository gate | `checkrepo` ok; **1,232 tracked files**; C/C++ tracked files 0; ignored 0 |

Residual debt that remains open (not cleared, not hidden):

- **FFI design**: the typed `llvm_sys` first slice is in (125 typed LLVM-C
  externs, independent package, module-private externs, C prototype naming/symbol
  restoration), but `llvm_shim`'s internal int handle table/state block and
  `abi_bridge.vel` conversion layer, the 7 `vela_mem_*` int addresses, the driver's
  `_exit`, `size_t` etc. as x64 int, no ownership/lifetime handle types, no
  32-bit/non-Windows remain open I-06/I-07 debt — not a mature FFI/OS design. The
  47 stdlib externs are converged into `std.sys`/`sys/windows.vel`, but `std.sys`
  is still a std module, Windows-only, with capability still lexical `unsafe`.
- **Full memory/safe-reference model (task-25, in_progress; first slice done, far
  from complete)**: the safe-reference first slice is merged (`&T`/`&mut T`,
  `&place`, `*r` read/write, conservative lexical borrow checking, 5 run + 24
  refuse, interpreter/LLVM parity); typed raw pointers are complete for all
  pointees (ptr-model). Still missing: NLL/last-use analysis, explicit lifetime
  parameters, returning references, reference fields/structs/enums/arrays/
  closures/globals, `&*r`/`&mut *r` reborrowing, rebinding, `*r += v`, method
  calls, references<->raw pointer/FFI conversions, Send/Sync/async references,
  Drop/partial moves, provenance/bounds/UB detection, array/`str`/`bytes` slice
  views (only `str` `s[a:b]`/`s[a:]`); borrows are root-binding granular (`&mut
  s.a` conflicts with `&s.b`). Until task-25 is done, do not claim memory safety,
  "safer than Rust" or production-ready.
- **Concurrency (task-38, open)**: after safety-api `Channel` is an opaque typed
  handle and raw access/codec/free/unlock/wait/join/shutdown are `unsafe def`, so
  safe code cannot directly reach raw addresses or forged handles; but `Mutex`/
  `Condvar`/`Channel`/`Thread` are still Copy values with no RAII/Drop/guard or
  ownership/lifetime, no `Mutex<T>`+poisoning, no Send/Sync, no generic
  `Sender[T]`/`Receiver[T]`, `std.thread` still only `(int) -> None` single-word
  entry, no typed thread spawn, no M:N; unsafe internals still have no runtime
  bounds/dangling/double-free/data-race checks.
- **Memory behaviour and stdlib audit (task-39, first slice done, rest open)**:
  encoding/str/path linearisation landed (8 KiB encoding 651.2 MB/385ms → 2.68
  MB/17ms; new 100 KiB 42ms/8.5MB; old base64 100 KiB theoretical 8.89GB); still
  open: runtime `ll_concat_into` malloc not released/arena reclamation, other std
  O(n log n) copying, allocation stats/limits/OOM, compiler-internal concat hotspots.
- **Language design baseline (task-40, completed at `7a21b21`)**: 11 domains / 241
  mechanisms, P0 42/P1 140/P2 59, 19 proposals; macros, annotations, cfg, const
  eval, `import *`, re-export, grouped imports, `pub(crate)`, module interfaces,
  prelude, full traits, slices etc. remain structural gaps; a baseline is not an
  implementation.
- **Build/test speed (task-19, in progress)**: `-Dev` single-generation dev fast
  path (seed inflate → build package tool → check compiler workspace → one
  self-compile → promote `build/vela.exe`; skips stage2 IR/fixpoint/seed repack/
  package-build smoke; measured 163s → 82s, also 97s O2 dev/56s warm, etc., varies
  with conditions; **not an acceptance gate** — acceptance still requires the full
  build+fixpoint+seed+tests); `VELA_NO_OPT=1` with `-Dev`/`-TestOnly` skips O2
  (dev only; the unoptimised compiler stack-overflows on large sources, never for
  acceptance); `-Shards N` parallel tests (6 shards full 546/0 ~136–163s; serial
  ~496s, measured at the old 487 suite); no incremental compilation/stdlib
  cache/parallel compilation; the 100× rustc target is untested and unmet.
- **task-15 backlog**: builtin cleanup, error/diagnostic unification, syntax completion.
- **Compiler architecture (task-36, in_progress)**: 5 >2k-line modules and the SCC
  clusters, heavy shared VM/tables/global state, lexical import/pub approximation,
  all `VM`/`Ctx`/`LG` fields `pub`, no `pub(package)`, `llvm_shim` internal int
  handle table/state block, std/tools packaging and root workspace,
  incremental/parallel compilation.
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
- **Hard targets remain unmet/unverified**: Python-like ease, safety stronger than
  Rust, runtime faster than C++, 100× faster builds than rustc, high concurrency
  with low latency and low footprint; the strict self-hosting boundaries
  (LLVM-C/OS ABI, precompiled seed stage0, PowerShell stage0/gzip, MSVC/UCRT
  libraries) remain and must not be reported as fully cleared.

Current work order (2026-12-30):

- **Completed/merged**: P0/P1 (task-32/33/34/35), task-37 (`765ebc9`), task-36
  Phase 1–3b (`592cf6a`, `2d84e00`), llvm-abi (`eba68d9`), ptr-model (`c4d0c86`),
  task-40 language design baseline (`7a21b21`), task-39 first slice (`2581dd1`),
  safety-api first slice (`7ea5821`), safe-refs first slice (`c79dbc7`), and
  task-19's `-Dev`/`VELA_NO_OPT`/`-Shards N`.
- **Next, in order**: task-36 remainder (large modules/SCC, shared state,
  visibility, internal int bridge, std/tools packaging and root workspace) →
  task-25 full memory/safe-reference model (NLL/lifetimes/returning references/
  fields/arrays/closures/globals/reborrowing/methods/Drop/partial moves/provenance/
  bounds/slice views, etc.; first slice merged but far from complete) → task-38
  `std.sync`/`std.thread` rework (RAII/Drop/guard, `Mutex<T>`+poisoning,
  Send/Sync, generic channels, typed thread spawn, M:N) → task-39 remainder
  (runtime concat/arena, other linearisation, allocation stats/limits/OOM,
  compiler-internal concat hotspots) → task-19 remainder (incremental compilation/
  stdlib cache/parallel compilation; 100× rustc untested/unmet) → task-15
  builtin/diagnostic/syntax backlog.
- **Ongoing**: task-36 remains **in_progress**; task-25 remains **in_progress**;
  the rest proceeds per the lead's schedule. Nothing unfinished is reported as done.

## 1. Owner targets

| Target | Meaning | Current status |
|---|---|---|
| Python-like ease | Simple, readable, familiar convenience: `async/await`, string interpolation/concatenation, `print`, `for`, imports, destructuring, minimal ceremony; new features do not expose compiler internals. | A design requirement, not a benchmark. Keep the convenient surface; rework implementation. |
| Runtime faster than C++ | On declared workloads, machine and optimisation level, Vela native code beats equivalent C++. Report ties/losses and variance. | **Measured 2026-12-25 (`c373a46`), no superiority claim.** With LLVM `default<O2>` enabled, Vela is ~2.08× faster than its `691819c` self on matmul but still ~15% slower than MSVC `/O2` C++ serial; sieve is at parity with unchecked C++. The C++ comparison sources were removed earlier; a fresh matched rerun is required before any current-tree claim. Raw data and limits: [baseline](PERFORMANCE_SAFETY_BASELINE.md) and `benches/results/`. |
| Safety at least comparable to Rust | Safe Vela has no memory unsafety or silent UB: checked indexing/overflow/conversion, no null/raw addresses in safe code, no use-after-free, audited FFI. | **Target, not certified.** Bounds/overflow/narrowing tests pass; the ownership/move slice and the safe-reference first slice are merged (`&T`/`&mut T`, conservative lexical borrow checking, 5 run + 24 refuse, interpreter/LLVM parity). Still missing: NLL/lifetimes, returning references, reference fields/arrays/closures/globals, `&*r` reborrowing, method calls, `Drop`/partial moves (task-25 still in_progress, incomplete); typed raw pointers now cover all pointees but carry no provenance, and out-of-bounds/dangling/double-free are still undetected UB; `std.mem` raw-address entry points are now `unsafe def` (safe code cannot call them) but unsafe internals have no bounds checks; array/`str`/`bytes` slice views are missing (only `str`'s `s[a:b]`/`s[a:]`); `std.sync`'s `Channel` is a typed handle and codec/free/unlock/wait/join are `unsafe def`, but `Mutex`/`Condvar` remain Copy typed handles with no RAII/Drop/Send/Sync/poisoning (task-38 open); `std.thread` still has only a `(int) -> None` single-word entry. Until task-25/38 are done, do not claim memory safety, "safer than Rust" or production-ready. Measured limits: [baseline](PERFORMANCE_SAFETY_BASELINE.md). |
| High concurrency, low latency, low footprint | Many async tasks/connections over few OS threads; low p50/p99 tail latency, small per-task and idle memory. | **Target, not measured.** Current async is single-thread cooperative FIFO (typed Future/Promise, cancel, TaskGroup); `std.thread` has real OS threads but only a `(int) -> None` single-word entry and typed handles cannot safely cross threads; no Send/Sync or M:N scheduling, and tail-latency/footprint measurements are not done (task-38). |
| Compile speed 100× faster than Rust | On matched source, toolchain and workload, Vela compilation wall time is 100× lower than rustc. | **Aspirational target; no matched rustc baseline yet, untested and unmet.** `-Dev` single-generation dev fast path (measured 163s → 82s in several runs, also 97s O2 dev/56s warm, etc.; **not an acceptance gate**); `VELA_NO_OPT=1` with `-Dev`/`-TestOnly` skips O2 (dev only; unoptimised output never for acceptance); `-Shards N` parallel tests (6 shards full 546/0 ~136–163s; serial ~496s at the old 487 suite); `-TestOnly -Fast -Filter` targeted runs are 4.5–17.3s. No incremental compilation/stdlib cache/parallel compilation (task-19 in progress). Report the real ratio if smaller. |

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
  `tools/link-compiler.vel`; task-36 Phase 1/2 replaced that with the
  `compiler/vela.pkg` workspace, and after llvm-abi it is 9 packages / 40 library
  modules, see section 0.)

### Merged — task-37, task-36 Phase 1–3b and post-2d84e00 slices (task-36 as a whole still in_progress)

**State:** task-37 merged in `765ebc9`; task-36 Phase 1/2/3a in `592cf6a`,
Phase 3b + checker type-consistency fixes + vela-pkg array-buffer fix merged in
`2d84e00`. Since then llvm-abi (`eba68d9`: typed `llvm_sys`, 9-package DAG,
module-private raw externs), ptr-model (`c4d0c86`), task-40 (`7a21b21`), task-39
first slice (`2581dd1`), safety-api (`7ea5821`), safe-refs first slice
(`c79dbc7`) and task-19's `-Dev`/`VELA_NO_OPT`/`-Shards N` merged. task-36 is
still **in_progress** and must not be marked complete; remaining work and next
steps are in section 0, compiler evidence in
[COMPILER_ARCHITECTURE.zh-CN.md](COMPILER_ARCHITECTURE.zh-CN.md).

- **Compiler architecture delivered**: 9 packages / 40 library modules under
  `compiler/pkgs` (42 `.vel` including 2 bin roots), real file=module/import/pub,
  acyclic package DAG: core, lexer, syntax, sema, interp, llvm_shim, **llvm_sys**,
  llvm_backend, driver; `tools/link-compiler.vel` and `build/compiler.vel`
  deleted; checkrepo has a `compiler/pkgs` layout gate and module line ratchet.
- **Still open**: the five >2,000-line modules `interp_exec` (2,300), `lower_expr`
  (2,296), `generics` (2,167), `parse_grammar` (2,109), `resolver` (2,058) and
  call-shape refactoring of the SCC clusters; shared VM/tables/global state;
  lexical-level import/pub approximation; all `VM`/`Ctx`/`LG` fields `pub` with no
  `pub(package)`; std/tools packaging and root workspace; incremental/parallel
  compilation.
- **FFI/OS boundary**: typed `llvm_sys` is in (12 opaque handles + 125 private
  LLVM-C externs + 125 typed wrappers; 7 `vela_*` helpers in `vela_mem.vel`;
  `abi_bridge.vel` the only shim-internal int<->typed conversion layer; one
  driver `_exit`); remaining FFI debt is the `llvm_shim` internal int handle
  table/state block, `abi_bridge.vel`, the 7 `vela_mem_*` int addresses, `size_t`
  etc. as x64 int, no ownership/lifetime handle types, and `std.sys`'s 47 externs
  on the x64 int-pointer ABI (I-06/I-07 complete items open). The std 47 externs
  are converged into `std.sys`/`sys/windows.vel` (typed facade, 0 externs in
  business modules), but `std.sys` is still a std module, Windows-only,
  capability is lexical `unsafe` + manual contract; after safety-api `std.mem`
  raw addresses and `std.bytes` raw access are `unsafe def`, `Buffer` is
  move-only, `Channel` is a typed handle with `unsafe def` codecs/free, and
  `mutex_unlock`/`condvar_wait`/`thread.join`/`net.shutdown` are `unsafe def`;
  `Mutex`/`Condvar`/`Channel`/`Thread` still have no RAII/Drop, Send/Sync,
  generic channels or typed thread spawn (task-38).
- **Related residual debt**: PowerShell stage0 wrappers and gzip codec,
  MSVC/UCRT library directories, precompiled seed stage0, and cross-platform/
  LLVM-C ABI. These remain open until a later task removes or redesigns them.

### P2 — Language, runtime, safety and evidence (task-36 remainder and later scheduling)

#### P2.1 Language 0.2 specification and frontend

- **task-40 (completed, `7a21b21`)**: the complete language design baseline is in
  [LANGUAGE_DESIGN_BASELINE.zh-CN.md](LANGUAGE_DESIGN_BASELINE.zh-CN.md) — 11
  domains / 241 mechanisms, P0 42 / P1 140 / P2 59, 19 proposals. Macros,
  annotations, cfg, const eval, `import *`, re-export, grouped imports,
  `pub(crate)`, module interfaces, prelude, full traits, slices, etc. remain
  structural gaps: implement against the baseline and write positive/negative
  conformance cases first.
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

- Advance task-25 (in_progress; first slice merged at `c79dbc7`, far from
  complete): `&T`/`&mut T`, `&place`/`&mut place`, `*r` read/write, reference
  parameters, conservative lexical borrow checking, `&T` Copy/`&mut T` move-only,
  interpreter `interp_ref.vel` + LLVM parity and 5 run + 24 refuse already exist;
  still missing NLL/last-use analysis, explicit lifetime parameters, returning
  references, reference fields/structs/enums/arrays/closures/globals, `&*r`/
  `&mut *r` reborrowing, rebinding, `*r += v`, method calls, references<->raw
  pointer/FFI conversions, Send/Sync/async references, `Drop`/partial moves, true
  non-null references; borrows are root-binding granular (`&mut s.a` conflicts
  with `&s.b`). Raw pointers (now all pointees) are not safe references and still
  have no provenance/bounds/UB detection. Add slice views for arrays/`str`/`bytes`
  (currently only `str`'s `s[a:b]`/`s[a:]`); `std.mem` raw-address APIs are now
  `unsafe def`, still an unsafe boundary rather than a safe abstraction.
- Harden the FFI boundary: capability values/handles and their lifetimes,
  module-level policy, unsafe methods, typed pointer ABI; reduce `mem`/`extern c`
  escape hatches from safe code.

#### P2.3 Async and concurrency

- Complete async methods, `async lambda`, arrays/fields of Future, cancellation
  timeouts/reason classification, task-local cancellation, group result streams,
  cancellation points in blocking calls, long-running record reclamation/GC.
- task-38 (open): rework `std.sync`/`std.thread` — RAII/Drop/guard,
  `Mutex<T>`+poisoning, static Send/Sync, generic `Sender[T]`/`Receiver[T]`,
  typed thread spawn, M:N; safety-api already turned raw address/forged handle/
  misuse-free entry points into `unsafe def` or private-field refusals, but
  `Mutex`/`Condvar`/`Channel`/`Thread` are still Copy values with no ownership/
  lifetime, codecs remain public `unsafe def`, typed handles cannot safely cross
  threads, and unsafe internals have no runtime checks.
- Static Send/Sync and a typed M:N runtime with cancellation, timeouts, task
  groups, channels and backpressure; measure low footprint and tail latency and
  verify cancellation/shutdown.

#### P2.4 Runtime and standard library

- Unicode `str`, owning `String`/builder, typed interpolation and formatting,
  `io.Writer`; `Result`/`?`; migrate compiler and std first.
- Mature stdlib: hashed Map/Set/Deque/Heap, file metadata/async IO, JSON/HTTP/TLS,
  timezone, logging, test framework, random, compression, unified error model;
  see STD_AUDIT, TEXT_FMT_IO and OWNED_TEXT_COLLECTIONS_FILEIO.
- task-39 (first slice merged at `2581dd1`): encoding/str/path linearisation
  (8 KiB encoding peak 651.2 MB/385ms → 2.68 MB/17ms; new 100 KiB 42ms/8.5MB; old
  base64 100 KiB theoretical 8.89GB); still open: runtime `ll_concat_into` malloc
  not released/arena reclamation, other std O(n log n) copying, allocation stats/
  limits/OOM, compiler-internal concat hotspots.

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
  added — measured 163s → 82s in several runs, also 97s O2 dev/56s warm, etc.,
  skipping stage2 IR/fixpoint/seed repack and package-build smoke, **not an
  acceptance gate**; `VELA_NO_OPT=1` with `-Dev`/`-TestOnly` skips O2 for dev only
  (never for acceptance; the unoptimised compiler stack-overflows on large
  sources); `-Shards N` parallel tests give 6-shard full 546/0 in ~136–163s vs
  serial ~496s (measured at the old 487 suite); still no incremental compilation/
  stdlib cache/parallel compilation; incremental module/front-end cache, parallel
  lowering where safe, removing duplicate work, faster IR pipeline, caching
  stdlib/type info are pending). The 100× target is aspirational, untested and
  unmet; report the real ratio if smaller.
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
  MSVC/UCRT library directories, or the remaining internal int-handle bridges
  (`llvm_shim` handle table/state block, `abi_bridge`, `vela_mem_*` int addresses,
  `std.sys`'s x64 int-pointer ABI) as cleared or mature before they are redesigned.
- Claiming Vela is safer than Rust, has a mature concurrency model or is
  production-ready before task-25/task-38 complete; calling the 9-package
  workspace the final architecture; or treating `-Dev` as an acceptance gate.
