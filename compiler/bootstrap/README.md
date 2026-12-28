# The bootstrap seed

`vela-seed.exe.gz` is the **only prebuilt binary asset** in the repository and
the only acceptable stage0: a clean checkout can start from this file and
nothing else compiled by anything but the repository itself.

| | |
|---|---|
| file | `compiler/bootstrap/vela-seed.exe.gz` |
| format | raw gzip stream of one Windows x64 PE executable, no tar wrapper |
| compressed size | 2,510,869 bytes |
| sha256 (gzip file) | `217685C86283C58A157AF499FAAB02C9CFDC8309156E0864A3BD1D78147769AC` |
| inflated size | 7,773,184 bytes |
| sha256 (inflated `build/vela.exe`) | `69170B520C7767512331F59A9ED66FA672EA5E7F7B42157D70ECBB7922C3DCC4` |

## What it is

A native Vela compiler executable built by this repository's own LLVM backend
from the Vela compiler sources (`compiler/src`, linked by
`tools/link-compiler.vel` into `build/compiler.vel`), gzip-compressed so the
checked-in asset stays small. It is not generated C and no C code generator is
involved. At run time it loads `LLVM-C.dll` from the directory beside it and
links the programs it builds with `lld-link.exe`; both are copied/located by
the build driver.

It is a **stage0 only**: `build/vela.exe` is regenerated from source in every
build, and the build's second generation is what `-RegenerateSeed` would pack
next. Nothing else in the tree is prebuilt.

## How it was produced

From a checkout whose `compiler/bootstrap/vela-seed.exe.gz` is the previous
seed:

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

The LLVM-C shim object (`runtime/vela_llvm_shim.c` → `build/vela_llvm_shim.obj`)
is compiled once by `cl.exe` invoked by absolute path with explicit include
directories; no `vcvars64.bat` or developer command prompt is used, and no
other step needs a C compiler. Linking needs no `cl.exe`/`vcvars`: the generated
link batch fills `LIB` from the installed MSVC toolset and Windows SDK
directories itself, so `lld-link` (invoked with `/brepro`) resolves
`libcmt.lib`, `user32.lib` and the rest without `/libpath` arguments or a
developer environment.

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
values in the table above in the same commit. The old seed was
2,510,943 bytes (`48CD060BE327FB574914DE666B6E89B121A6BE10A9D7E1EBBBF3A6056E3E6D8C`).

`tools/check-repository.ps1` (Vela: `tools/check-repository.vel`) allows this
one tracked binary and still enforces the `-MaxMB` size limit on it.
