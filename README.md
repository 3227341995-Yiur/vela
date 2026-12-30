# Vela

Vela is a self-hosted systems programming language with explicit static types,
braced blocks, an arena runtime and no garbage collector. The compiler is written
in Vela. Its **only native code generator is LLVM**; a shared-front-end interpreter
is used for direct execution and differential tests.

> **Status: prototype / breaking redesign in progress.** Current baseline: main
> `6590f11` (2026-12-30). The P0 complete self-hosting closure (0 tracked C/C++
> sources, `runtime/` deleted, 0 C runtime exports, Vela build/test/check tools,
> one reproducible seed) and the Rust-style directory layout are done; the
> compiler is a `compiler/vela.pkg` workspace of 9 packages and 40 library
> modules (IR fixpoint 54,736,467 bytes, full suite 570/0 with 1,010 captures,
> checkrepo ok with 1,281 tracked files). Toolchain binaries are built in the
> default `oz` size tier (compiler 4,976,128 bytes, seed 1,767,303 bytes; not
> halved — −40.85% compiler / −35.03% seed; vela-pkg.exe 345,600 bytes) and
> build/test have content-hashed Vela caches (warm `build.exe -Quiet`
> ~0.78–1.1s on the scripts-core branch, full test suite 1.0s, full suite 570/0
> with 1,010 captures). Script-source total lines/bytes are halved (5,636
> lines/203,676 B → 2,717 lines/99,734 B) — not code-volume halving (pure code
> lines 4,744→2,698, −43.1%). The implementation is **not production-mature**: task-36 is still
> in_progress; task-25 (full memory/borrow model) is in_progress with the first
> and second safe-reference slices merged (returned references with single-input
> lifetime elision, reborrow, compound assignment, methods through references)
> but still conservative and far from complete — no NLL, explicit lifetimes,
> reference fields/aggregates, slices, `Drop` or provenance; task-38
> (`std.sync`/`std.thread` rework), task-39 (linear stdlib builders and runtime
> memory behaviour) and task-19 (build/test speed) are open; task-40 delivered the
> language design baseline at `7a21b21`. Until task-25 is done, do not claim
> memory safety, "safer than Rust" or production-readiness. The language surface
> is being redesigned from first principles in
> [docs/REDESIGN.md](docs/REDESIGN.md); old prototype syntax and the old C
> backend are not compatibility targets.

## Quick start

Requirements: Windows, Windows PowerShell (the stage0 launcher and the gzip
codec for the bootstrap seed), the pinned LLVM 23.1.1 package, and the Visual
Studio C++ build tools for their MSVC/UCRT library directories only
(`libcmt.lib` and friends, which `lld-link` needs to link a program). There is
no C source in the repository: the compiler's typed LLVM-C bindings are the
`compiler/pkgs/llvm_sys` package (12 opaque handle types, 129 private
`unsafe extern c def` declarations checked against the LLVM 23.1.1 headers,
129 typed `pub unsafe def llvm_c_*` wrappers, and the 7 `vela_*` raw-memory
helpers in `vela_mem.vel`); the `compiler/pkgs/llvm_shim` package is the Vela
adapter (92 `unsafe def vshim_*`, with `abi_bridge.vel` the only layer that
converts the shim's internal int handles/state block to typed handles), and the
driver has one private `_exit` extern. All Vela runtime semantics are generated
LLVM IR with zero C runtime exports, and the compiler bootstrap is a native
binary seed. No C compiler is invoked and no developer command prompt or
`vcvars64.bat` is needed: the generated link batch fills `LIB` from the installed
MSVC toolset and Windows SDK directories itself.

```powershell
# One-time: fetch the portable LLVM 23.1.1 package beside this checkout.
powershell -ExecutionPolicy Bypass -File tools\fetch-llvm.ps1

# Build: stage0 launcher (inflate the seed, compile tools/build.vel) ->
# Vela driver (source linker, self-hosted compiler, LLVM IR fixpoint, package
# tool, lexer).  No C compiler, shim object or cl.exe step is involved.
powershell -ExecutionPolicy Bypass -File tools\build.ps1

# The driver is itself Vela (build\build.exe); its switches are:
#   build\build.exe -RegenerateSeed   re-pack the verified stage2 as the seed
#   build\build.exe -Tests            build, then run the full suite
#   build\build.exe -TestOnly         run the suite against build\vela.exe
#   build\build.exe -Dev              single-generation dev fast path (measured 163s -> 88s with the size tier; not an acceptance gate)
#   build\build.exe -Shards N         run the whole suite in N parallel shards (6-shard full 570/0; warm cached run 0.71-0.80s,
#                                     ~136-181s cold vs ~500s serial)
#   VELA_NO_OPT=1 (env) with -Dev/-TestOnly: dev-only skip of O2 (unoptimised output never for acceptance;
#                                     the unoptimised compiler stack-overflows on large sources)
#   VELA_SIZE_OPT=oz|os|off (env): optimisation tier for the toolchain binaries the build compiles
#                                     (default oz; user `vela build/run` output stays default<O2>)
#   VELA_NO_CACHE=1 (env): bypass the content-hashed build/test caches under build/cache
#   -Fast, -Filter text, -UpdateDigests, -Quiet, -Report path
#   (-UpdateDigests and -Filter stay serial; sharding hashes test paths, keeps the fixpoint in the last shard)

# Run or compile a program.  examples/README.md indexes the showcase programs.
.\build\vela.exe run   examples\ledger\main.vel
.\build\vela.exe build examples\ledger\main.vel
.\examples\ledger\main.exe

# Full conformance run (the fixpoint self-build is included).
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Tests
```

The compiler is a single binary plus `LLVM-C.dll` in `build/`. The build,
test-suite and repository-check logic is Vela: `tools/build.vel` (build,
fixpoint, seed re-pack, test driver), `tests/run_tests.vel` (suite) and
`tools/check-repository.vel` (hygiene gate). The PowerShell files are thin
stage0 wrappers or optional helpers: `tools/build.ps1` restores the seed and
launches the Vela driver, `tools/seed.ps1` is the gzip codec, `tests/run.ps1`
and `tools/check-repository.ps1` forward to the Vela tools, and
`tools/fetch-llvm.ps1` is an optional LLVM downloader. `-Dev` is a
single-generation dev fast path: seed inflate → build package tool → check the
compiler workspace → one self-compile → promote `build/vela.exe`; it skips
stage2 IR, LLVM IR fixpoint, seed repack and package-build smoke. Measured
163s → 88s with the size tier (earlier 82s at O2; also 97s O2 dev / 56s warm,
etc.; conditions vary). `VELA_NO_OPT=1` with `-Dev`/`-TestOnly` skips O2 for dev
only (outputs are unoptimised and never valid for acceptance; the unoptimised
compiler stack-overflows on large sources). `VELA_SIZE_OPT=oz|os|off` selects
the toolchain optimisation tier (default `oz`: `default<O2>` plus
`optsize`/`minsize`, internal linkage except `main`, `globaldce`, two
`iroutliner` passes; user `vela build/run` output stays `default<O2>`, and
`-Dev` keeps O2 for the self-compile). The size tier has not reached the
"halve the binaries/scripts" target: compiler 8,412,672 → 4,976,128 bytes
(−40.85%), seed 2,719,827 → 1,767,303 bytes (−35.03%). `VELA_NO_CACHE=1`
bypasses the content-hashed build/test caches under `build/cache`.
`-Shards N` runs the suite in N parallel shards (6-shard full 570/0; cold
~136–181s vs ~500s serial); sharding uses path hashes, keeps the fixpoint in the last
shard, and `-UpdateDigests`/`-Filter` remain serial.
**Dev modes are not an acceptance gate** — acceptance still requires the full
build + fixpoint + seed repack + full suite with the normal O2 compiler.

**Build/test cache (Vela-only, merged at `f777fa3`, `tools/build.vel`).** The
cache lives under `build/cache`, keys content with 64-bit FNV hashes (a double
hash), includes `VELA_NO_OPT`/`VELA_STD`/`VELA_SELF`/the effective
`VELA_SIZE_OPT` tier and other inputs in its key, never caches a failure, and
always runs `-Filter`/`-UpdateDigests`. It is written in Vela only (no other
language). Warm measurements (`team/scripts-core` branch, after the script
rewrite; parallel load varies): `build\build.exe -Quiet` **0.78–1.1s**, full
test suite **1.0s**; the unchanged PowerShell stage0 `tools\build.ps1 -Quiet`
warm full build **3.3s** (**not** the 100×/2.5s target — the bottleneck is
inflating the seed 0.46s, recompiling `build.vel` with the seed ~1.5–2s, cache
hit ~0.8–1.1s, and PowerShell startup/DLL copying; build logic was not moved
into PowerShell). Earlier `92714b4` measurements (`build.exe -Quiet`
0.548–0.611s median 0.56s, `-TestOnly -Shards 6` 0.71–0.80s median 0.76s,
`tests\run.ps1 -Quiet -Shards 6` median 1.10s, stage0 2.79–4.13s median
3.1–3.6s) are historical. Cold/full builds cost more with the size tier:
about 428s steady state (~498s transitional; ~276s at O2) and 88s for `-Dev`.

Build and test scratch lives under ignored repo-local temp directories
(`build/tmp`, `tests/.work/tmp`). Build outputs are never checked in; the one
checked-in bootstrap asset is the compressed native compiler seed, whose
sha256, origin and reproducible regeneration steps are recorded in
[compiler/bootstrap/README.md](compiler/bootstrap/README.md). See
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the pipeline and directory map.

## Repository map

```text
compiler/
  vela.pkg / vela.lock workspace manifest and lock (9 packages)
  pkgs/<pkg>/src/      Vela compiler (core, lexer, syntax, sema, interp,
                       llvm_shim — the Vela LLVM-C adapter (abi_bridge.vel is
                       its only int-handle <-> typed-handle conversion layer) —
                       llvm_sys — 12 opaque handle types + 129 private typed
                       LLVM-C externs + vela_mem.vel — llvm_backend, driver;
                       real file modules with import/pub, no concatenation)
  bootstrap/vela-seed.exe.gz
                       checked-in native bootstrap seed: a gzip-compressed Vela
                       compiler executable built by this LLVM backend from Vela
                       sources (bootstrap only; inflated into build/vela.exe)
  bootstrap/README.md  seed record: sha256, origin, reproducible regeneration
library/
  std/src/
    <module>/mod.vel   std.* modules: bytes, collections, encoding, fmt, fs, io,
                       iter, math, mem, net, path, str, sync, sys, test, text,
                       thread, time; sys is the OS/PAL boundary (windows.vel
                       holds the 47 externs); std.mem raw-address operations and
                       std.bytes raw access are `unsafe def`, Buffer is
                       move-only, Channel is an opaque typed handle with unsafe
                       codecs; no examples, demos or build outputs live here
examples/              runnable showcase programs (modules, generics, text and
                       IO, async, native threads); see examples/README.md
benches/            runtime benchmark programs and harness
tests/
  manifest.txt         every conformance case and its expected mode
  run_tests.vel        test runner, written in Vela
  cases/               corpus (core, llvm, modules, probes)
  fixtures/pkg/        package/workspace/lock fixtures and negative manifests
  golden/              expectations and lexer/parser digest locks
tools/                 Vela-native build driver (build.vel), repository check
                       (check-repository.vel) and package tool source
                       (vela-pkg.vel, built as build/vela-pkg.exe);
                       thin PowerShell stage0 wrappers (build.ps1, seed.ps1,
                       check-repository.ps1; tests/run.ps1 lives under tests/)
                       and the optional helper fetch-llvm.ps1; link-compiler.vel
                       has been deleted
docs/                  architecture, redesign, roadmap (English + 中文)
build/                 generated outputs (ignored)
```

## Design goals

The targets are Python-like ease of use, runtime performance better than C++,
memory and type safety at least comparable to Rust, high concurrency with low
latency and low footprint, and compilation up to 100× faster than Rust. These are
**targets, not measured facts**. The current status and measurement protocol are
recorded in [docs/ROADMAP.md](docs/ROADMAP.md).

The next language revision keeps the Python-like conveniences: `async/await`,
string `+`/`+=` and `f"..."` interpolation, `print`, `elif`, `pass`,
destructuring and `errdefer`. It replaces their scattered compiler special cases
with one coherent type system, trait-based formatting, a typed async runtime and
library interfaces. See the design reset in [docs/REDESIGN.md](docs/REDESIGN.md),
the full [language design audit](docs/LANGUAGE_AUDIT.zh-CN.md), and the Chinese
redesign at [docs/REDESIGN.zh-CN.md](docs/REDESIGN.zh-CN.md).

P0 self-hosting closure is complete (0 tracked C/C++ sources, `runtime/`
deleted, 0 C runtime exports, build/test/check logic in Vela, one reproducible
precompiled seed). Remaining boundaries are not cleared: FFI/OS ABI (the typed
`llvm_sys` first slice is in, but the `llvm_shim` internal int handle
table/state block, `abi_bridge.vel`, the 7 `vela_mem_*` int addresses and
`std.sys`'s 47 externs still use the x64 int-pointer ABI; no 32-bit/non-Windows),
PowerShell stage0 and gzip codec, MSVC/UCRT library directories, precompiled
seed stage0, and Windows-only/LLVM-C ABI. Stdlib status: all 47 `unsafe extern c
def` declarations live in `std.sys.windows` (business modules have 0 externs).
After the safety-api slice, `std.mem`'s `block/release/load_i64/store_i64/
load_byte/store_byte/copy/fill` and the matching 8 `std.sys.mem_*`, `std.bytes`
raw access (`text_at/store_text/load_u8/store_u8/append_bytes`), and
`std.sync`'s `channel_to_word/from_word`, mutex/condvar codecs,
`channel_free/mutex_free/condvar_free`, `mutex_unlock`, `condvar_wait`,
`thread.join` and `net.shutdown` are `unsafe def`; `Buffer` is move-only;
`Channel` is an opaque typed handle (private int raw, no safe codec; invalid
safely returns errors); `mutex_lock`, wake, `spawn` and `close_socket` remain
safe. Safe code therefore cannot reach raw addresses or forged handles, but
unsafe internals still have no runtime bounds/dangling/double-free/data-race
checks. Still missing: `Mutex`/`Condvar`/`Channel`/`Thread` RAII/Drop/guard,
`Mutex<T>`+poisoning, Send/Sync, generic `Sender[T]`/`Receiver[T]`, typed
thread spawn, M:N (task-38). Memory safety: the first and second safe-reference
slices are merged — the first at `c79dbc7` (`&T`/`&mut T`, `&place`/`&mut
place`, `*r` read/write, reference parameters, conservative lexical borrow
checking, interpreter/LLVM parity) and the second at `de21926` (returned
references with single-input lifetime elision, `&*r`/`&mut *r` reborrowing,
`*r += v`, and methods through references with auto-deref; 570 checks = 11 run +
42 refuse reference cases, 1,010 captures). The model is still conservative and
**not** complete: no NLL/last-use analysis, no explicit `'a` lifetime
annotations, no multi-input reference disambiguation, no reference fields/
aggregates/closures/globals or methods returning references, no array/`str`/
`bytes` slice views, no `Drop`/partial moves, no provenance/bounds/UB detection;
borrows stay root-binding granular and typed raw pointers still carry no
provenance (task-25 in_progress, far from complete). Do not claim memory safety
or "safer than Rust" until task-25 is done. Build/test speed (task-19): the
Vela-only content-hashed build/test cache is in; warm measurements on the
`team/scripts-core` branch are `build\build.exe -Quiet` **0.78–1.1s**, full test
suite **1.0s**, and **3.3s** through the unchanged PowerShell stage0 (below the
100×/2.5s target); cold size-tier builds cost ~428s. Script-source halving is
**done** (`88165cd`/`6590f11`): `tools/build.vel` 815 lines/30,072 B,
`tests/run_tests.vel` 406/15,167 B, `tools/check-repository.vel` 254/10,488 B,
`tools/vela-pkg.vel` 1,242/44,007 B (total 2,717 lines/99,734 B; 5,636
lines/203,676 B before; 48.2% lines/49.0% bytes) — **not code-volume halving**
(pure code lines 4,744→2,698, −43.1%; comments 572→19, blank 320→0, 2-space
indent). Pkg old/new exe match on all 60/60 fixture cases (`pkg_cli` 70
assertions), fixpoint 54,736,467, 570/0, checkrepo 1,281 tracked; small-tool
halving is limited by the static CRT floor. The toolchain size tier
(`VELA_SIZE_OPT=oz|os|off`, default `oz`) shrinks the compiler to 4,976,128
bytes, the seed to 1,767,303 bytes and vela-pkg.exe to 345,600 bytes, but
did **not** halve the binaries; hard targets remain unmet and uncertified.

## Documentation

- [Architecture](docs/ARCHITECTURE.md) · [中文](docs/ARCHITECTURE.zh-CN.md)
- [Language redesign (RFC)](docs/REDESIGN.md) · [中文](docs/REDESIGN.zh-CN.md)
- [Convenience syntax: comparison chains and conditional expressions](docs/CONVENIENCE_SYNTAX.md) · [中文](docs/CONVENIENCE_SYNTAX.zh-CN.md)
- [Full language design audit (Chinese)](docs/LANGUAGE_AUDIT.zh-CN.md)
- [Generics and trait constraints, first slice (Chinese)](docs/GENERICS.zh-CN.md)
- [Memory and typed raw pointers slice (Chinese)](docs/MEMORY_MODEL.zh-CN.md) — `*const T`/`*mut T`, `unsafe def`, pointer primitives, typed `std.mem` allocation and FFI pointer ABI; native-only and explicit limits
- [Standard-library maturity audit (Chinese)](docs/STD_AUDIT.zh-CN.md)
- [Packages, workspaces, manifests and project layout (Chinese)](docs/PACKAGES.zh-CN.md)
- [Runtime self-hosting audit (Chinese)](docs/RUNTIME_SELFHOST.zh-CN.md)
- [Performance and memory-safety baseline (2026-12-25)](docs/PERFORMANCE_SAFETY_BASELINE.md) — measured numbers, raw data, unsupported guarantees
- [Roadmap and measurement targets](docs/ROADMAP.md) · [中文](docs/ROADMAP.zh-CN.md)
- [Contributing](CONTRIBUTING.md)
