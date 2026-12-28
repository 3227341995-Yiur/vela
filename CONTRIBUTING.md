# Contributing to Vela

Vela is pre-1.0 and in a breaking redesign. Do not add compatibility shims for
prototype syntax or removed commands. See [docs/REDESIGN.md](docs/REDESIGN.md)
before changing the language surface.

## Setup

1. Install Visual Studio C++ build tools and PowerShell.
2. Fetch the pinned LLVM next to this checkout:
   `powershell -ExecutionPolicy Bypass -File tools\fetch-llvm.ps1`
3. Build: `powershell -ExecutionPolicy Bypass -File tools\build.ps1`
4. Run the suite: `powershell -ExecutionPolicy Bypass -File tests\run.ps1`

`tools\build.ps1 -Tests` builds and then runs the full suite. `tests\run.ps1 -Fast`
skips the self-build fixpoint, and `tests\run.ps1 -Filter <text>` runs matching
case names.

## Source changes

- The compiler lives in `compiler/src/`. It is written in Vela; there is no C
  code generator. The only native backend is `llvm_backend.vel`; the interpreter
  must agree with it.
- `compiler/bootstrap/vela-seed.exe.gz` is the frozen native bootstrap seed: a
  gzip-compressed Vela compiler executable that this repository's LLVM backend
  built from Vela sources. Do not edit it by hand; after a green
  `tools\build.ps1` (fixpoint included), `tools\build.ps1 -RegenerateSeed`
  re-packs the verified second generation. The generated C bootstrap
  (`bootstrap/vela.c`) and the old-emitter C path are retired -- do not add a
  C compiler seed or a C code generator back. `compiler/src/llvm_shim.vel` is the
  hand-written Vela LLVM-C bridge: its `unsafe extern c def` block is the whole
  foreign surface (opaque handles and C strings cross as `int`), and the
  `vshim_*` functions with the handle table, validation and error messages are
  Vela. Do not reintroduce a C shim or a header-driven declaration generator.
- Library code lives in `library/std/src/`; examples live only at top-level `examples/`.
- Directory conventions follow Rust where Vela has no reason to differ: the
  repository benchmark programs and harness live in `benches/`, and `vela new`
  creates `src/main.vel` (or `src/lib.vel` with `--lib`), `tests/`, `examples/`,
  `benches/` and `.gitignore`. Vela keeps its own package manager and formats
  (`vela.pkg`, `vela.lock`, `[dependency.*]`, the `vela-pkg` tool); workspace
  member directories are whatever `[workspace] members` lists.
- Never commit `build/`, `tests/.work/`, object files, binaries or fetched LLVM.
  The one tracked binary is the native bootstrap seed above.
- Add language features through the type system and standard library, not new
  compiler-side type switches for `print`/formatting. Update the redesign/spec
  and negative tests with the implementation.

## Tests

- `tests/manifest.txt` lists cases (`<mode> <name> <path>`); inputs are under
  `tests/cases/`, expectations in `tests/golden/`.
- `tests/run.ps1 -UpdateDigests` runs a digest-only pass that regenerates only
  lexer/parser digest locks and never writes `.out`/`.err` expectations. Change
  `.out`/`.err` only when behaviour intentionally changes, and explain why in
  the commit.
- A change to the front end should keep the LLVM IR fixpoint green. The test
  runner builds `build/compiler.vel` with `build/vela.exe`, runs the built
  compiler, and compares emitted LLVM IR byte for byte.
- Run `powershell -ExecutionPolicy Bypass -File tools\check-repository.ps1` before
  proposing a change.

## Commits

Keep commits focused. State the design reason, the commands run, and any
target (runtime speed, safety, compile speed) only with the corresponding
measured evidence. Update English and Chinese documentation together.
