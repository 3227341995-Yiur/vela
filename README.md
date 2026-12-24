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

Requirements: Windows, PowerShell, Visual Studio C++ build tools (for the C
runtime and the bootstrap compiler), and the pinned LLVM package.

```powershell
# One-time: fetch the portable LLVM 23.1.1 package beside this checkout.
powershell -ExecutionPolicy Bypass -File tools\fetch-llvm.ps1

# Build: C runtime objects -> bootstrap compiler -> source linker -> self-hosted
# compiler -> IR fixpoint. No C code generator is involved after bootstrap.
powershell -ExecutionPolicy Bypass -File tools\build.ps1

# Run or compile a program.
.\build\vela.exe run   examples\hello.vel
.\build\vela.exe build examples\hello.vel
.\examples\hello.exe

# Full conformance run (the fixpoint self-build is included).
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Tests
```

The compiler is a single binary plus its runtime objects and `LLVM-C.dll` in
`build/`. Build outputs are never checked in. See
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the pipeline and directory map.

## Repository map

```text
compiler/
  src/                 Vela compiler: lexer, parser, resolver, checker,
                       interpreter, LLVM backend, driver and diagnostics
  bootstrap/vela.c     checked-in bootstrap compiler (C, bootstrap only)
runtime/               C runtime for generated programs + LLVM shim
stdlib/                Vela standard-library modules
  examples/            runnable standard-library examples
examples/              small standalone examples
benchmarks/            runtime benchmark programs and harness
tests/
  manifest.txt         every conformance case and its expected mode
  run_tests.vel        test runner, written in Vela
  cases/               corpus (core, llvm, modules, probes)
  golden/              expectations and lexer/parser digest locks
tools/                 build, test, LLVM fetch, source linker and repository checks
docs/                  architecture, redesign, roadmap (English + 中文)
build/                 generated outputs (ignored)
```

## Design goals

Vela's owner has set three demanding targets: runtime performance better than
C++, memory and type safety at least comparable to Rust, and compilation up to
100× faster than Rust. These are **targets, not measured facts**. The current
status and the measurement protocol are recorded in
[docs/ROADMAP.md](docs/ROADMAP.md).

The next language revision removes compiler-side ad-hoc formatting and builtin
type dispatch. Strings, interpolation, formatting, I/O and container operations
will be expressed through one coherent type system and library interfaces. See
the design reset in [docs/REDESIGN.md](docs/REDESIGN.md) and the Chinese version
[docs/REDESIGN.zh-CN.md](docs/REDESIGN.zh-CN.md).

## Documentation

- [Architecture](docs/ARCHITECTURE.md) · [中文](docs/ARCHITECTURE.zh-CN.md)
- [Language redesign (RFC)](docs/REDESIGN.md) · [中文](docs/REDESIGN.zh-CN.md)
- [Full language design audit (Chinese)](docs/LANGUAGE_AUDIT.zh-CN.md)
- [Roadmap and measurement targets](docs/ROADMAP.md) · [中文](docs/ROADMAP.zh-CN.md)
- [Contributing](CONTRIBUTING.md)
