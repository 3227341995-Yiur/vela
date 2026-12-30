# The bootstrap seed

`vela-seed.exe.gz` is the **only prebuilt binary asset** in the repository and
the only acceptable stage0: a clean checkout can start from this file and
nothing else compiled by anything but the repository itself.

| | |
|---|---|
| file | `compiler/bootstrap/vela-seed.exe.gz` |
| format | raw gzip stream of one Windows x64 PE executable, no tar wrapper |
| compressed size | 1,767,303 bytes |
| sha256 (gzip file) | `DE0CFCD8C6CCA5795E78EEC64481C617B48C74407267211E2D5F3FD21D217D4D` |
| inflated size | 4,976,128 bytes |
| sha256 (inflated `build/vela.exe`) | `D2DDA0D37EBD3BACDAA2E45DDFD20D692F87B934FE41CDEC17DB76A2627E57E5` |

## What it is

A native Vela compiler executable built by this repository's own LLVM backend
from the Vela compiler package workspace (`compiler/vela.pkg`, 9 packages under
`compiler/pkgs/<name>/src`: core, lexer, syntax, sema, interp, llvm_shim,
llvm_sys, llvm_backend, driver), gzip-compressed so the checked-in asset stays
small. There is no C source in the repository: the typed LLVM-C bindings are the
`compiler/pkgs/llvm_sys` package (12 opaque handle types, 129 private typed
LLVM-C externs, 129 typed wrappers, 7 `vela_*` helpers in `vela_mem.vel`), and
`compiler/pkgs/llvm_shim` is the Vela adapter whose `abi_bridge.vel` converts
the internal int handles/state block to typed handles; no C code generator or C
compiler is involved. At run time the compiler loads `LLVM-C.dll` from the
directory beside it and links the programs it builds with `lld-link.exe`.

It is a **stage0 only**: `build/vela.exe` is regenerated from source in every
build, and the build's second generation is what `-RegenerateSeed` would pack
next. Nothing else in the tree is prebuilt.

## How it was produced

From the current tree (2026-12-30: `de21926` safe-refs phase 2 merged, plus the
toolchain size tier), the build ran with the previous seed, verified the LLVM
IR fixpoint (**54,736,467 bytes identical**; full suite 570/0, 1010 captures)
and the verified size-tier stage2 was packed with the canonical codec.
Historical: the `c79dbc7` tree seed was produced with fixpoint 54,242,435 and
full suite 546/0; the Phase 3b tree seed with 51,378,068 and 462/0; the
llvm-abi intermediate seed with 52,067,667 and 487/0.

The toolchain binaries are built in the compiler's size tier
(`VELA_SIZE_OPT=oz` by default, selected by `tools/build.vel` per compiler
invocation and by the thin `.ps1` wrappers for `tools/build.vel` and
`tools/check-repository.vel`).  LLVM 23 removed `-Os`/`-Oz` as pipeline levels,
so the tier is `default<O2>` with the `optsize`/`minsize` attribute on every
function definition, internal linkage for every function except `main`,
`globaldce`, and two `iroutliner` passes; it shrinks the compiler from
8,412,672 to 4,976,128 bytes and the seed from 2,719,827 to 1,767,303 bytes.
Every program a user builds with `vela build`/`vela run` keeps the unchanged
`default<O2>` pipeline and the same output; `VELA_NO_OPT` and `-Dev` keep their
existing dev-only meaning, and `VELA_SIZE_OPT=off` builds the tools at O2 for a
faster toolchain build.

```powershell
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -RegenerateSeed
```

The Vela build driver (`tools/build.vel`, compiled to `build/build.exe`):

1. inflates the previous seed into `build/vela.exe`;
2. builds `tools/vela-pkg.vel` with it → `build/vela-pkg.exe`;
3. `vela check compiler --target-dir build/cpkg --locked` goes through
   `vela-pkg`: every lib and bin target of the compiler workspace is checked
   with the `--pkg-context` the tool writes to
   `build/cpkg/.vela-pkg-context.txt` (a copy becomes
   `build/compiler-pkg-context.txt` for the tests);
4. self-compiles `compiler/pkgs/driver/src/main.vel` with the seed and that
   package context in the size tier → `driver/src/main.exe`, moved to
   `build/compiler.exe`; when the seed predates the size tier (or the compiler
   source changed) that compiler recompiles itself in the size tier so the
   verified second generation is the size-tier binary;
5. emits LLVM IR for the same package entry (same context) from both
   generations, without the size tier (the ordinary `default<O2>` IR), and
   compares it byte for byte (the IR fixpoint);
6. promotes the second generation to `build/vela.exe` and, with
   `-RegenerateSeed`, gzip-compresses it back to this file;
7. smoke-builds the whole workspace with the promoted compiler through
   `vela-pkg build compiler --target-dir build/pkgbuild --locked` (the `--out`
   package path, which does not write `.ll` text); the `driver` bin must be
   produced and the `lexer` bin is copied to `build/vela-lexer.exe`.

`build` no longer re-enters itself as `emit-llvm` to write a scratch `.ll`:
the emitter and the object writer are the same in-process code, and whether
`LLVM-C.lib` belongs on the link line is decided from the loaded program text
(`LLVMContextCreate`). That is also what lets the `--out` package build link a
compiler that carries the LLVM-C bridge.

No C compiler and no shim object are involved at any step. Linking gets the C
runtime and the OS import libraries from the `LIB` directory the generated link
batch discovers itself in the installed MSVC toolset and Windows SDK
directories (Visual Studio's MSVC/UCRT libraries are still needed as link
inputs), and `lld-link` is invoked with `/brepro`; `vcvars64.bat` is never
called. The seed recorded here is the second, byte-reproducible generation (the
same seed rebuilds to the same hash).

## Reproducibility

The build is deterministic for the same sources, compiler and toolset:

* `-RegenerateSeed` re-packs the verified second generation, never the seed it
  started from;
* the compiler is built by the fixpoint-checked compiler, and `lld-link` is
  called with `/brepro` (the PE timestamp is a hash of the inputs, not the
  clock), so two builds of the same source produce byte-identical
  executables;
* `tools/seed.ps1 pack` uses .NET's `GZipStream` at `CompressionLevel.Optimal`
  on Windows PowerShell 5.1; it writes a fixed gzip header with no timestamp,
  so compressing the same bytes twice gives the same gzip bytes;
* running `tools\build.ps1 -RegenerateSeed` twice in a row from the same seed
  leaves this file byte-identical.

The hash above is tied to that canonical codec. A different gzip implementation
may write a different (equally valid) stream for the same executable; only
`tools/seed.ps1` + `tools/build.vel` define the canonical seed.

For this recorded seed: the verified size-tier stage2 (`build/vela.exe`, SHA-256
`D2DDA0D37EBD3BACDAA2E45DDFD20D692F87B934FE41CDEC17DB76A2627E57E5`) was packed
with `tools/seed.ps1 pack`; inflating the seed back gave a byte-identical
executable, and a second pack of the same input produced a byte-identical gzip.
The repack is the same canonical codec that `-RegenerateSeed` calls after the
fixpoint.

## Regenerating

After changing anything under `compiler/` (the fixpoint must stay green), run
`tools\build.ps1 -RegenerateSeed`, then update the size and both sha256 values
in this table in the same commit. Previous recorded seeds include 2,564,457
bytes (`397823F3CD84DCCE877DAA82BAEA6C0D1F34AA5D64D08DB85CBCDF3BD72AE502`,
Phase 3b tree), 2,593,107 bytes
(`280517728EBF6C1EC48AF2D6708A95755557F2FF3C1334F767223CD9B175A173`, llvm-abi
merge), 2,561,787
bytes (`3026913A4A2C2F99AADF7D7006C8510A0F8A6740F2C606755BB30CCE43F39833`,
Phase 3c) and 2,560,859 bytes
(`5BC9178F61BEA8C8E441ECC56159C54C67C4945FA33B4D45CED993C063844003`, the
package modules for checker/interpreter/parser/llvm_shim); before that the
Phase 3a seed was 2,558,972 bytes
(`6811AFE5AA631AB8BAE8378D07FCEC82925CA30C7380497A7500C0144E5D39A2`), the
package workspace seed was 2,553,854 bytes
(`31A26121B0121A214DB3E8598B19236082D4A89CEAB3A42ED31D528384FD6ECF`), the
first package-workspace seed was 2,552,694 bytes
(`6E2D1B85358935F8A14C5FF51C73BE63E5B83C13E938AAA51425AC839C4D8BE9`), the
module-split seed was 2,552,975 bytes
(`4DF01E4F059408A5575FAD8663E38F598B785C910BA84EC5876C37131D75FEA4`), and
the `63df312` seed was 2,551,645 bytes
(`307392C43F6502B34CC6A85C3417C8618E5FFE11FF6340F5CCDAFB7049012D16`).

Seed/bootstrapping order: the seed before the module split cannot build the
package workspace (its `build` re-enters `emit-llvm` without `--pkg-context`,
and its `--out` path skips the `.ll` that decided `LLVM-C.lib` linking). The
module-split step with the fixed driver is the seed that builds the package
tree. Roll back source and seed together; do not keep the generated
`build/compiler.vel` as a fallback (it no longer exists).

`tools/check-repository.ps1` (Vela: `tools/check-repository.vel`) allows this
one tracked binary and still enforces the `-MaxMB` size limit on it. It also
requires the `compiler/pkgs` workspace layout and enforces the compiler module
line-count ratchet (2,000 lines by default; explicit non-growing allowances for
the five large modules still to be split — see
`docs/COMPILER_ARCHITECTURE.zh-CN.md`).
