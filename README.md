# Vela

Vela is a self-hosted systems programming language with explicit static types,
braced blocks, an arena runtime and no garbage collector. The compiler is written
in Vela. Its **only native code generator is LLVM**; a shared-front-end interpreter
is used for direct execution and differential tests.

> **Status: prototype / breaking redesign in progress.** The repository layout and
> native backend were consolidated in this tree. The language surface is being
> redesigned from first principles in [docs/REDESIGN.md](docs/REDESIGN.md); old
> prototype syntax and the old C backend are not compatibility targets.

## Quick start

Requirements: Windows, Windows PowerShell (the stage0 launcher and the gzip
codec for the bootstrap seed), the pinned LLVM 23.1.1 package, and -- while
`runtime/vela_llvm_shim.c` is the one remaining C source -- a Visual Studio C++
toolset used **only** to compile the LLVM-C shim object. No developer command
prompt is needed: the build driver finds `cl.exe` by absolute path with its
include directories passed explicitly, and linking gets the C runtime and SDK
libraries from the `LIB` directory the generated link batch discovers itself.
Linking and building ordinary programs never invoke `cl.exe` or `vcvars64.bat`.
All Vela runtime semantics are generated LLVM IR with zero C runtime exports;
the compiler bootstrap is a native binary seed.

```powershell
# One-time: fetch the portable LLVM 23.1.1 package beside this checkout.
powershell -ExecutionPolicy Bypass -File tools\fetch-llvm.ps1

# Build: stage0 launcher (inflate the seed, compile tools/build.vel) ->
# Vela driver (LLVM-C shim object, source linker, self-hosted compiler, LLVM
# IR fixpoint, package tool, lexer).  No generated C compiler and no cl.exe
# bootstrap step are involved.
powershell -ExecutionPolicy Bypass -File tools\build.ps1

# The driver is itself Vela (build\build.exe); its switches are:
#   build\build.exe -RegenerateSeed   re-pack the verified stage2 as the seed
#   build\build.exe -Tests            build, then run the full suite
#   build\build.exe -TestOnly         run the suite against build\vela.exe
#   -Fast, -Filter text, -UpdateDigests, -Quiet, -Report path

# Run or compile a program.  examples/README.md indexes the showcase programs.
.\build\vela.exe run   examples\ledger\main.vel
.\build\vela.exe build examples\ledger\main.vel
.\examples\ledger\main.exe

# Full conformance run (the fixpoint self-build is included).
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Tests
```

The compiler is a single binary plus its shim object and `LLVM-C.dll` in
`build/`. The build, test-suite and repository-check logic is Vela:
`tools/build.vel` (build, fixpoint, seed re-pack, test driver),
`tests/run_tests.vel` (suite) and `tools/check-repository.vel` (hygiene gate).
The PowerShell files are thin stage0 wrappers or optional helpers:
`tools/build.ps1` restores the seed and launches the Vela driver,
`tools/seed.ps1` is the gzip codec, `tests/run.ps1` and
`tools/check-repository.ps1` forward to the Vela tools, `tools/fetch-llvm.ps1`
is an optional LLVM downloader, and `tools/gen-shim-decls.ps1` regenerates
`compiler/src/llvm_shim.vel` from the shim header.

Build and test scratch lives under ignored repo-local temp directories
(`build/tmp`, `tests/.work/tmp`). Build outputs are never checked in; the one
checked-in bootstrap asset is the compressed native compiler seed, whose
sha256, origin and reproducible regeneration steps are recorded in
[compiler/bootstrap/README.md](compiler/bootstrap/README.md). See
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the pipeline and directory map.

## Repository map

```text
compiler/
  src/                 Vela compiler: lexer, parser, resolver, checker,
                       interpreter, LLVM backend, driver, diagnostics and
                       pkgctx.vel (package-context loader / package imports)
  bootstrap/vela-seed.exe.gz
                       checked-in native bootstrap seed: a gzip-compressed Vela
                       compiler executable built by this LLVM backend from Vela
                       sources (bootstrap only; inflated into build/vela.exe)
  bootstrap/README.md  seed record: sha256, origin, reproducible regeneration
runtime/               LLVM-C shim (the only remaining C source; runtime semantics are generated LLVM IR; zero C runtime exports)
library/
  std/src/
    <module>/mod.vel   std.* packages: bytes, encoding, fs, io, math, mem,
                       net, path, str, sync, test, thread, time; no examples,
                       demos or build outputs live here
examples/              runnable showcase programs (modules, generics, text and
                       IO, async, native threads); see examples/README.md
benchmarks/            runtime benchmark programs and harness
tests/
  manifest.txt         every conformance case and its expected mode
  run_tests.vel        test runner, written in Vela
  cases/               corpus (core, llvm, modules, probes)
  fixtures/pkg/        package/workspace/lock fixtures and negative manifests
  golden/              expectations and lexer/parser digest locks
tools/                 Vela-native build driver (build.vel), source linker,
                       repository check (check-repository.vel) and package tool
                       source (vela-pkg.vel, built as build/vela-pkg.exe);
                       thin PowerShell stage0 wrappers (build.ps1, seed.ps1,
                       check-repository.ps1; tests/run.ps1 lives under tests/)
                       and optional helpers (fetch-llvm.ps1, gen-shim-decls.ps1)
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
