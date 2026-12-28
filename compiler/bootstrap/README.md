# The bootstrap seed

`vela-seed.exe.gz` is the **only prebuilt binary asset** in the repository and
the only acceptable stage0: a clean checkout can start from this file and
nothing else compiled by anything but the repository itself.

| | |
|---|---|
| file | `compiler/bootstrap/vela-seed.exe.gz` |
| format | raw gzip stream of one Windows x64 PE executable, no tar wrapper |
| compressed size | 2,551,645 bytes |
| sha256 (gzip file) | `307392C43F6502B34CC6A85C3417C8618E5FFE11FF6340F5CCDAFB7049012D16` |
| inflated size | 7,907,328 bytes |
| sha256 (inflated `build/vela.exe`) | `B34B2A14F39F4DB718824A1BFFA43FC9A6851BF95A452D1DD9400AB908E2F12A` |

## What it is

A native Vela compiler executable built by this repository's own LLVM backend
from the Vela compiler sources (`compiler/src`, linked by
`tools/link-compiler.vel` into `build/compiler.vel`), gzip-compressed so the
checked-in asset stays small. There is no C source in the repository: the
compiler's LLVM-C bridge (`compiler/src/llvm_shim.vel`) is Vela, and no C code
generator or C compiler is involved. At run time the compiler loads
`LLVM-C.dll` from the directory beside it and links the programs it builds with
`lld-link.exe`.

It is a **stage0 only**: `build/vela.exe` is regenerated from source in every
build, and the build's second generation is what `-RegenerateSeed` would pack
next. Nothing else in the tree is prebuilt.

## How it was produced

From a checkout whose `compiler/bootstrap/vela-seed.exe.gz` was the previous
seed (the 2,551,720-byte seed from the shim-removal merge,
`3BFE6FA37DB7EA5E4A70317A5DA47EAF98217B68A52FE402476E972E5ACAEF27`):

```powershell
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -RegenerateSeed
```

The Vela build driver (`tools/build.vel`, compiled to `build/build.exe`):

1. inflates the previous seed into `build/vela.exe`;
2. builds `tools/link-compiler.vel` with it and links `compiler/src` into
   `build/compiler.vel`;
3. self-compiles `build/compiler.vel` with the seed → `build/compiler.exe`;
4. emits LLVM IR for `build/compiler.vel` from both generations and compares
   it byte for byte (the IR fixpoint);
5. promotes the second generation to `build/vela.exe` and, with
   `-RegenerateSeed`, gzip-compresses it back to this file.

No C compiler and no shim object are involved at any step. Linking gets the C
runtime and the OS import libraries from the `LIB` directory the generated link
batch discovers itself in the installed MSVC toolset and Windows SDK
directories (Visual Studio's MSVC/UCRT libraries are still needed as link
inputs), and `lld-link` is invoked with `/brepro`; `vcvars64.bat` is never
called. The first regeneration in this integration started from the previous
shim-removal seed, whose linker logic predates `/brepro`, so the build was run
twice: the seed recorded here is the second, byte-reproducible generation (the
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
  leaves this file byte-identical (verified for the recorded hash above).

The hash above is tied to that canonical codec. A different gzip implementation
may write a different (equally valid) stream for the same executable; only
`tools/seed.ps1` + `tools/build.vel` define the canonical seed.

## Regenerating

After changing anything under `compiler/src` (the fixpoint must stay green),
run `tools\build.ps1 -RegenerateSeed`, then update the size and both sha256
values in the table above in the same commit. The seed this one was built from
was 2,551,720 bytes (`3BFE6FA37DB7EA5E4A70317A5DA47EAF98217B68A52FE402476E972E5ACAEF27`,
the shim-removal merge); before that the C-shim seed was 2,510,869 bytes
(`217685C86283C58A157AF499FAAB02C9CFDC8309156E0864A3BD1D78147769AC`).

`tools/check-repository.ps1` (Vela: `tools/check-repository.vel`) allows this
one tracked binary and still enforces the `-MaxMB` size limit on it.
