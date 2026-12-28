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
codec for the bootstrap seed), the pinned LLVM 23.1.1 package, and the Visual
Studio C++ build tools for their MSVC/UCRT library directories only
(`libcmt.lib` and friends, which `lld-link` needs to link a program). There is
no C source in the repository: the compiler's LLVM-C bridge
(`compiler/src/llvm_shim.vel`) is Vela, all Vela runtime semantics are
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
`tools/fetch-llvm.ps1` is an optional LLVM downloader.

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
                       interpreter, the Vela LLVM-C bridge (`llvm_shim.vel`),
                       LLVM backend, driver, diagnostics and pkgctx.vel
                       (package-context loader / package imports)
  bootstrap/vela-seed.exe.gz
                       checked-in native bootstrap seed: a gzip-compressed Vela
                       compiler executable built by this LLVM backend from Vela
                       sources (bootstrap only; inflated into build/vela.exe)
  bootstrap/README.md  seed record: sha256, origin, reproducible regeneration
library/
  std/src/
    <module>/mod.vel   std.* packages: bytes, encoding, fs, io, math, mem,
                       net, path, str, sync, test, thread, time; no examples,
                       demos or build outputs live here
examples/              runnable showcase programs (modules, generics, text and
                       IO, async, native threads); see examples/README.md
benches/            runtime benchmark programs and harness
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
                       and the optional helper fetch-llvm.ps1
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
