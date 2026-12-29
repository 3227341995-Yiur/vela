# Contributing to Vela

Vela is pre-1.0 and in a breaking redesign. Do not add compatibility shims for
prototype syntax or removed commands. See [docs/REDESIGN.md](docs/REDESIGN.md)
before changing the language surface.

## Setup

1. Install Windows PowerShell and the Git command line (2.32 or newer for the
   repository check). A Visual Studio C++ toolset is needed only for its
   MSVC/UCRT library directories (`libcmt.lib` and friends, which `lld-link`
   links against). There is no C source in the repository and no C compiler is
   invoked: no developer command prompt is required, `vcvars64.bat` is never
   called, and the generated link batch fills `LIB` from the installed toolset
   and Windows SDK directories itself. The harness has been checked without
   `LIB`/`INCLUDE` or Visual Studio on `PATH`.
2. Fetch the pinned LLVM next to this checkout (only if you do not already have
   an LLVM 23.1.1 tree; `VELA_LLVM` points at one):
   `powershell -ExecutionPolicy Bypass -File tools\fetch-llvm.ps1`
3. Build: `powershell -ExecutionPolicy Bypass -File tools\build.ps1`
4. Run the suite: `powershell -ExecutionPolicy Bypass -File tests\run.ps1`

`tools\build.ps1` is a thin stage0 launcher: it inflates the checked-in seed
into `build/vela.exe`, compiles `tools/build.vel` to `build/build.exe`, and
runs it with the caller's arguments. The build and test logic itself is Vela
(`tools/build.vel`): `build\build.exe -Tests` builds and then runs the full
suite, `build\build.exe -RegenerateSeed` re-packs the verified second
generation as the seed, and `build\build.exe -TestOnly` runs the suite without
rebuilding. `tests\run.ps1 -Fast` skips the self-build fixpoint,
`tests\run.ps1 -Filter <text>` runs matching case names, and
`tests\run.ps1 -UpdateDigests` refreshes only the lexer/parser digest locks.
`build\build.exe -Dev` is a single-generation dev fast path (seed inflate → build
package tool → check compiler workspace → one self-compile → promote
`build/vela.exe`; skips stage2 IR, fixpoint, seed repack and package-build smoke;
measured 163s vs ~5.5min full, byte-identical to the verified `2d84e00` stage2).
It is **not an acceptance gate**: full build, fixpoint, seed repack and the full
suite remain required for acceptance.

## Source changes

- The compiler is the `compiler/` package workspace (`compiler/vela.pkg`, 8
  packages under `compiler/pkgs/<package>/src`, `compiler/vela.lock`). It is
  written in Vela; there is no C code generator and no source concatenation
  (`tools/link-compiler.vel` and `build/compiler.vel` are gone). Files are real
  modules: default private, explicit `pub`, `from ... import ...`, and every
  package's `[dependency.*]` entries are exactly the packages it imports; the
  package DAG is acyclic. The only native backend is the `llvm_backend` package
  (its lib root `llvm_backend.vel`); the interpreter must agree with it.
- `compiler/bootstrap/vela-seed.exe.gz` is the only prebuilt asset and the only
  accepted stage0: a gzip-compressed Vela compiler executable that this
  repository's LLVM backend built from Vela sources. Do not edit it by hand;
  after a green `tools\build.ps1` (fixpoint included),
  `tools\build.ps1 -RegenerateSeed` (or `build\build.exe -RegenerateSeed`)
  re-packs the verified second generation, and the size/sha256 recorded in
  `compiler/bootstrap/README.md` must be updated in the same commit. The
  generated C bootstrap (`bootstrap/vela.c`) and the old-emitter C path are
  retired -- do not add a C compiler seed or a C code generator back.
  The `compiler/pkgs/llvm_shim` package is the hand-written Vela LLVM-C bridge
  (its own package, the compiler's `llvm-sys` layer): `src/llvm_c.vel` holds the
  130 `unsafe extern c def` declarations (123 LLVM-C + 7 `vela_*` raw-memory
  helpers) plus one thin `llvm_c_*` wrapper each (opaque handles and C strings
  cross as `int`); the 92 `unsafe def vshim_*` functions (87 `pub`) with the
  handle table, validation and error messages are Vela; the driver has one more
  `_exit` extern. Do not reintroduce a C shim or a header-driven declaration
  generator.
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
  runner builds the package entry `compiler/pkgs/driver/src/main.vel` with
  `build/vela.exe` and `--pkg-context build/compiler-pkg-context.txt` (written
  by a build), runs the built compiler from `build/` (where `LLVM-C.dll` is),
  and compares emitted LLVM IR byte for byte. `build\build.exe -TestOnly`
  needs that context file, so run one build first.
- Run `powershell -ExecutionPolicy Bypass -File tools\check-repository.ps1` before
  proposing a change. The check itself is Vela (`tools/check-repository.vel`,
  run by `build\check-repository.exe`); the wrapper only builds and runs it.

## Commits

Keep commits focused. State the design reason, the commands run, and any
target (runtime speed, safety, compile speed) only with the corresponding
measured evidence. Update English and Chinese documentation together.
