# Vela

Vela is a self-hosted systems programming language with explicit static types,
braced blocks, an arena runtime and no garbage collector. The compiler is written
in Vela. Its **only native code generator is LLVM**; a shared-front-end interpreter
is used for direct execution and differential tests.

> **Status: prototype / breaking redesign in progress.** Current baseline: main
> `2d84e00` (2026-12-29). The P0 complete self-hosting closure (0 tracked C/C++
> sources, `runtime/` deleted, 0 C runtime exports, Vela build/test/check tools,
> one reproducible seed) and the Rust-style directory layout are done; the
> compiler is a `compiler/vela.pkg` workspace of 8 packages and 38 modules
> (IR fixpoint 51,378,068 bytes, full suite 462/0, checkrepo ok with 1,056
> tracked files). The implementation is **not production-mature**: task-36 is
> still in_progress, and task-25 (full memory/borrow model), task-38
> (`std.sync`/`std.thread` rework), task-39 (memory behaviour/base64 O(n²)) and
> task-40 (complete language design baseline) remain open. Until task-25 is
> done, do not claim Vela is safer than Rust or production-ready. The language
> surface is being redesigned from first principles in
> [docs/REDESIGN.md](docs/REDESIGN.md); old prototype syntax and the old C
> backend are not compatibility targets.

## Quick start

Requirements: Windows, Windows PowerShell (the stage0 launcher and the gzip
codec for the bootstrap seed), the pinned LLVM 23.1.1 package, and the Visual
Studio C++ build tools for their MSVC/UCRT library directories only
(`libcmt.lib` and friends, which `lld-link` needs to link a program). There is
no C source in the repository: the compiler's LLVM-C bridge is the
`compiler/pkgs/llvm_shim` package (hand-written Vela; `src/llvm_c.vel` holds the
130 `unsafe extern c def` declarations — 123 LLVM-C + 7 `vela_*` raw-memory
helpers — and the driver has one more `_exit`), all Vela runtime semantics are
generated LLVM IR with zero C runtime exports, and the compiler bootstrap is a
native binary seed. No C compiler is invoked and no developer command prompt or
`vcvars64.bat` is needed: the generated link batch fills `LIB` from the
installed MSVC toolset and Windows SDK directories itself.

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
#   build\build.exe -Dev              single-generation dev fast path (163s vs ~5.5min full; not an acceptance gate)
#   build\build.exe -Shards N         run the whole suite in N parallel shards (6-shard full 487/0 in ~136s vs 496s serial)
#   VELA_NO_OPT=1 (env) with -Dev/-TestOnly: dev-only skip of O2 (outputs unoptimised; never for acceptance)
#   -Fast, -Filter text, -UpdateDigests, -Quiet, -Report path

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
stage2 IR, LLVM IR fixpoint, seed repack and package-build smoke. Measured 163s,
and the produced compiler is byte-identical to the verified `2d84e00` stage2
SHA-256 `CF9F1F5C...`. **It is not an acceptance gate** — acceptance still
requires the full build + fixpoint + seed repack + full suite.

Build and test scratch lives under ignored repo-local temp directories
(`build/tmp`, `tests/.work/tmp`). Build outputs are never checked in; the one
checked-in bootstrap asset is the compressed native compiler seed, whose
sha256, origin and reproducible regeneration steps are recorded in
[compiler/bootstrap/README.md](compiler/bootstrap/README.md). See
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the pipeline and directory map.

## Repository map

```text
compiler/
  vela.pkg / vela.lock workspace manifest and lock (8 packages)
  pkgs/<pkg>/src/      Vela compiler (core, lexer, syntax, sema, interp,
                       llvm_shim — the Vela LLVM-C bridge whose llvm_c.vel holds
                       the raw externs — llvm_backend, driver; real file modules
                       with import/pub, no concatenation)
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
                       holds the 47 externs); no examples, demos or build
                       outputs live here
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
precompiled seed). Remaining boundaries are not cleared: FFI/OS ABI (the
compiler `llvm_shim` still uses the x64 int-pointer ABI; typed `llvm-sys` is not
done), PowerShell stage0 and gzip codec, MSVC/UCRT library directories,
precompiled seed stage0, and Windows-only/LLVM-C ABI. Stdlib status: all 47
`unsafe extern c def` declarations live in `std.sys.windows` (the `net`/`mem`/
`sync`/`thread`/`fs` business modules have 0 externs and no `unsafe`); `std.sys`
is a safe typed facade but still a std module, Windows-only, and not a
standalone `vela.pkg` package; `std.mem` remains the raw-address bottom layer;
`std.sync`'s channel is still an `int` token and `Mutex`/`Condvar` are Copy
typed handles with public `to_word`/`from_word` (unsafe); `std.thread` has only
a `(int) -> None` single-word entry (task-38); the complete memory/borrow model
awaits task-25.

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
