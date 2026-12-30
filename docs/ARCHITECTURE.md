# Vela architecture

This document describes the tree as it exists now. Current baseline: main
`6590f11` (2026-12-30). It does not preserve old plans or present proposed
features as implemented. The next language surface is in [REDESIGN.md](REDESIGN.md).

## Invariants

1. **The compiler is written in Vela.** The compiler bootstrap is a native
   binary seed -- a Vela compiler executable this repository's LLVM backend
   built from Vela sources (`compiler/bootstrap/vela-seed.exe.gz`). There is no
   C source: the typed LLVM-C bindings are the `compiler/pkgs/llvm_sys` leaf
   package (12 opaque handle types, 129 private LLVM-C `unsafe extern c def`
   declarations plus 129 typed wrappers, 7 `vela_*` raw-memory helpers in
   `vela_mem.vel`); `llvm_shim` is the Vela adapter whose `abi_bridge.vel` is the
   only int-handle <-> typed-handle conversion layer (`llvm_c.vel` is deleted);
   the driver has one more private `_exit` extern; all runtime semantics are
   generated LLVM IR.
2. **One native backend.** After the front end, `llvm_backend.vel` builds a
   module, runs LLVM's default O2 pipeline over it (`vshim_optimize_module`),
   emits the object through in-process libLLVM and invokes `lld-link`. There is
   no C code generator, `emit-c`, `build-c`, or fallback backend.
3. **One front end, two executors.** The interpreter and native code share lexer,
   parser, resolver and checker (safe references have `interp_ref.vel`); the
   interpreter exists for direct execution and differential tests.
4. **Generated files are not source.** Outputs go to `build/` and ignored
   `tests/.work/`. The one checked-in binary asset is the compressed native
   bootstrap seed `compiler/bootstrap/vela-seed.exe.gz`; the generated C
   bootstrap compiler (`vela.c`) and the old-emitter C path are retired.

## Layout

```text
compiler/vela.pkg        workspace manifest: 9 packages, virtual workspace
compiler/vela.lock       canonical package graph lock (committed)
compiler/pkgs/           core (state, support, modreg, tables, type_info),
                         lexer (+ bin vela-lexer), syntax (parser root,
                         parse_grammar, parse_base), sema (resolver, generics,
                         checker root, check_own, check_async, check_helpers,
                         check_ptr, check_ref), interp (interpreter root, interp_exec,
                         interp_values, interp_tables, interp_ref),
                         llvm_sys (llvm_sys: 12 opaque handle types + 129 private
                         typed LLVM-C externs + 129 typed llvm_c_* wrappers;
                         vela_mem: 7 vela_* raw-memory helpers),
                         llvm_shim (llvm_shim root, shim_helpers,
                         abi_bridge: the only int-handle/state-block <-> typed
                         handle conversion layer; llvm_c.vel deleted),
                         llvm_backend (lib root, lg, lower_expr, lower_stmt,
                         emit_misc, emit_async, rt_async, rt_support, rt_helpers,
                         rt_io_os, ir_builder, lower_ptr),
                         driver (+ bin vela, dump, pkgctx; one private _exit)
compiler/bootstrap/      native bootstrap seed (gzip Vela compiler executable)
library/std/src/         standard-library packages, one directory per module:
                         <module>/mod.vel (bytes, collections, encoding, fmt, fs,
                         io, iter, math, mem, net, path, str, sync, sys, test,
                         text, thread, time); namespace std.*; sys is the OS/PAL
                         boundary (windows.vel holds the 47 unsafe extern c);
                         since safety-api std.mem raw-address operations and
                         std.bytes raw access are `unsafe def`, Buffer is
                         move-only, Channel is an opaque typed handle
examples/                runnable examples; never nested inside the library
benches/             Vela runtime benchmark sources and harness
tests/                   manifest, Vela test runner (supports <shard> <count>),
                         cases/, golden/
tools/                   Vela build driver (-Dev, VELA_NO_OPT, -Shards N),
                         LLVM fetch, repo checks with a module line-count ratchet
                         and ABI gate; vela-pkg.vel: package manager / CLI front end
docs/                    architecture, redesign, roadmap
build/                   generated output (ignored)
```

## Pipeline

- Interpret: source (+ imported modules) -> lexer -> syntax -> sema (generics ->
  resolver/checker) -> interp.
- Native: the same front end -> `llvm_backend` (through `llvm_shim` -> `llvm_sys`) -> LLVM `default<O2>` passes on
  the module -> verified LLVM object -> `lld-link` (with `LLVM-C.lib` where the
  program calls LLVM-C) -> executable. `emit-llvm` prints this
  post-optimization IR; the checks the front end emitted stay explicit control
  flow, so passes remove only what they can prove redundant.
- `build` is the only native build command. `emit-llvm` exists only as an
  inspection/debugging command.

## Packages and workspaces

`build/vela-pkg.exe` (from `tools/vela-pkg.vel`) owns the strict line-oriented
`vela.pkg` manifest, virtual workspaces, path dependencies, the canonical
`vela.lock`, target discovery (`tests/`, `examples/`, `benches/`), `vela new`,
and the package commands `new/manifest/lock/check/build/run/test`. `vela new`
follows the Rust/Cargo project directory layout (`src/main.vel` by default or
`src/lib.vel` with `--lib`, plus `tests/`, `examples/`, `benches/` and
`.gitignore`; no default `docs/`, `stdlib/` or `tools/`). `build/vela.exe`
delegates those commands to it. The compiler does not parse manifests: the
package tool passes a tab-separated package context with `--pkg-context`, and
`compiler/pkgs/driver/src/pkgctx.vel` uses it only for package-qualified imports and the
workspace `stdlib/` overlay. Plain `.vel` arguments keep the original
single-file compiler commands and their interpreter/native behaviour. Details,
predecessor comparison and gaps: [PACKAGES.zh-CN.md](PACKAGES.zh-CN.md).

The compiler itself is the `compiler/` workspace: 9 packages under
`compiler/pkgs/<package>/src`, each with a `vela.pkg` whose
`[dependency.<name>]` entries are exactly the packages it imports. The package
DAG is acyclic: `core`, `lexer` and `llvm_sys` are leaves; `syntax` depends on
`core` and `lexer`; `sema` on `core`, `lexer`, `syntax`; `interp` on `core`,
`sema`; `llvm_shim` on `llvm_sys`; `llvm_backend` on `core`, `llvm_shim` (not
`llvm_sys`); only `driver` depends on every stage. Files are modules (default
private, explicit `pub`, `from ... import`), and non-`pub` `unsafe extern c def`
declarations are module-private in multi-file programs (`name$<file>`, the back
end restores the C symbol); the previous `tools/link-compiler.vel` splice has
been deleted. Modules are still compiled as a whole program (all imported modules
merged and renamed); there is no per-package object file or incremental build.
The audit, the target DAG, the FFI split (`llvm_sys` is the typed LLVM-C binding
package with 129 private typed externs and `vela_mem.vel`'s 7 `vela_*` helpers;
`llvm_shim` is the Vela adapter whose `abi_bridge.vel` is the only int<->typed
conversion layer; the driver has one private `_exit`; std's 47 OS/C externs were
converged by task-37 into `library/std/src/sys/windows.vel` behind `std.sys`, and
safety-api made raw-address/forged-handle entry points `unsafe def` —
see [FFI_SYS_BOUNDARY.zh-CN.md](FFI_SYS_BOUNDARY.zh-CN.md)) and the phases are in
[COMPILER_ARCHITECTURE.md](COMPILER_ARCHITECTURE.md).

## Node capacity and the arena gap

The AST pool is 147,456 nodes (`NODE_MAX()` in `state.vel`; `nd` arrays are
1,474,560 words) and the token pool is 393,216 tokens (`tk` is 2,359,296 words;
`tkf`/`flt` are 393,216 floats, one per token). Before this raise the linked
compiler (main `1a9e590`) measured 138,685 of 139,264 nodes and 262,002 of
262,144 tokens — 579 and 142 free — so the arena helpers could not be added
without moving both caps. The shared layout with the other self-host branches:
nodes below 131,072 stay at `MEM_NT` (1,600,000) and nodes
131,072..147,455 live at `MEM_NT2` (1,432,000), ending at 1,563,071;
`MEM_LIBROOT` is 1,580,000, the package context occupies
1,400,000..1,431,296 and the package tool's option region
(1,595,000..1,595,600) stays above the second bank. Every stage addresses the
node table only through `nt_get`/`nt_put`, so no other caller changes; the
LLVM literal/struct-type cache is `NODE_MAX()+1024 = 148,480` words. Bootstrap
history: a transitional layout-only source (no arena changes) was built by the
previous 139,264-node/262,144-token seed — its own 138,685 nodes and 262,002
tokens fit — and `-RegenerateSeed` packed that seed; the arena slice was then
built by the new-capacity seed and `-RegenerateSeed` packed the final stage-2
seed. Only the final seed is checked in.

`generics.vel` runs before the resolver: it expands generic `def`/`struct`
templates at explicit type arguments, validates `trait`/`impl` constraints, and
rewrites constrained `T.method(...)` calls to the concrete impl functions. The
rest of the pipeline sees ordinary monomorphic declarations. Design and gaps:
[GENERICS.zh-CN.md](GENERICS.zh-CN.md).

Typed raw pointers (`*const T`/`*mut T`) are a language type: their type record keeps
the pointee in word 5, their packed kind is `K_PTR` with the pointee kind and
mutability in the payload, and `unsafe def` is a flag on the def node checked while
its body is walked. The pointer primitives (`ptr_load/store/offset/eq/is_null/
to_int/size_of/align_of/addr_of`) are shared checker rules and LLVM lowering; the
interpreter refuses them by name (native-only slice), because it has no host address
space. The ptr-model slice (`c4d0c86`) completed typed raw pointers for all
pointees (bool/f32/struct/array/nested/function/generics), `addr_of` places,
alloc/realloc/memcpy/alignment/cast and generic interaction; they still carry no
provenance and out-of-bounds/dangling/double-free remain undetected UB.
**Safe references (safe-refs first slice `c79dbc7` and second slice `de21926`)**
add `&T`/`&mut T`, `&place`/`&mut place`, `*r` reads, `*r = v`/`(*r).f = v`/
`(*r)[i] = v` writes, reference parameters, conservative lexical borrow
checking, `&T` Copy/`&mut T` move-only, interpreter `interp_ref.vel` + LLVM
parity (first slice), and returned references with single-input lifetime
elision, `&*r`/`&mut *r` reborrowing, `*r += v`, methods through references with
auto-deref (`check_ref.vel`; second slice). The reference tests are now 11 run +
42 refuse; full suite 570 checks, 1,010 captures. **task-25 is still
in_progress/incomplete**: NLL/last-use analysis, explicit lifetime parameters
(`'a`), multi-input reference disambiguation, reference fields/structs/enums/
arrays/closure/global aggregates, methods returning references, references<->
raw pointer/FFI, Send/Sync/async references, `Drop`/partial moves, dynamic
provenance/bounds/UB detection and array/`str`/`bytes` slice views (only
`str`'s `s[a:b]`/`s[a:]`) are missing; borrows are root-binding granular
(`&mut s.a` conflicts with `&s.b`). Safe references remain conservative and are
**not** "safer than Rust". `std.mem` raw-address operations are now `unsafe def`
(safety-api) but remain an unsafe boundary with no runtime bounds checks.
Details, references and the full gap list:
[MEMORY_MODEL.zh-CN.md](MEMORY_MODEL.zh-CN.md).

## Self-hosting

`compiler/bootstrap/vela-seed.exe.gz` is a native compiler binary seed: a Vela
compiler executable produced by this repository's own LLVM backend from the Vela
compiler sources (no C code generator and no generated C compiler are involved in
producing or using it). It is checked in gzip-compressed and
only starts a fresh checkout; `build/vela.exe` is regenerated from source in
every build. It is the only prebuilt asset and the only accepted stage0; its
sha256, origin and reproducible regeneration are recorded in
[compiler/bootstrap/README.md](../compiler/bootstrap/README.md).

The build logic is Vela (`tools/build.vel`, compiled to `build/build.exe`).
`tools/build.ps1` is only the stage0 launcher: it restores `build/vela.exe`
from the seed and compiles `tools/build.vel` with it. The driver inflates the
native seed into `build/vela.exe`, builds `tools/vela-pkg.vel`, checks the
`compiler/` package workspace through `vela-pkg` (`--pkg-context`, `--locked`)
into `build/cpkg` (whose context is also copied to
`build/compiler-pkg-context.txt` for the tests), self-compiles
`compiler/pkgs/driver/src/main.vel` with that context, compares the LLVM IR
generated by both generations for the same package entry byte for byte, then
promotes the second generation to `build/vela.exe`. After promotion it smoke
builds the whole workspace through `vela-pkg build compiler` (the `--out`
path) into `build/pkgbuild`, which also produces `vela-lexer`.
`-RegenerateSeed` re-packs the verified second generation as the next seed; this
is the only step that refreshes the checked-in binary asset. A seed older than
the module split cannot build the package tree (its `build` re-entered
`emit-llvm` without a package context and its `--out` path skipped the `.ll`
that decided `LLVM-C.lib`); the checked-in seed is the fixed compiler, and the
bootstrap order is recorded in COMPILER_ARCHITECTURE §3.5.

There is no C source in the repository: the compiler's typed LLVM-C bindings are
the `compiler/pkgs/llvm_sys` package (129 private typed externs, 12 opaque handle
types, 129 wrappers, 7 `vela_*` helpers in `vela_mem.vel`); `llvm_shim` is the
Vela adapter whose `abi_bridge.vel` is the only int<->typed conversion layer
(`llvm_c.vel` is deleted); the driver keeps one private `_exit`. Linking and ordinary
`vela build` runs use no C compiler: the generated link batch fills `LIB` from
the installed MSVC toolset and Windows SDK library directories (Visual Studio's
MSVC/UCRT libraries are still needed as link inputs; no `cl.exe` is invoked and
no `vcvars64.bat` is called), and `lld-link` runs with `/brepro`, so the same
source and compiler produce byte-identical executables. That is what makes
`-RegenerateSeed` reproducible. The gzip codec is `tools/seed.ps1` (Vela has no
compression primitive); `-Quiet`, `-Tests`, `-TestOnly`, `-Fast`, `-Filter`,
`-UpdateDigests` and `-Report` are driver switches. `-Dev` is a single-generation
dev fast path (seed inflate → build package tool → check compiler workspace → one
self-compile → promote `build/vela.exe`; skips stage2 IR/fixpoint/seed repack and
package-build smoke; measured 163s → 88s with the size tier; 82s, 97s O2 dev and
56s warm are earlier; **not an acceptance gate**). `VELA_NO_OPT=1` with
`-Dev`/`-TestOnly` skips O2 for dev only (unoptimised output is never valid for
acceptance; the unoptimised compiler stack-overflows on large sources).
`VELA_SIZE_OPT=oz|os|off` selects the toolchain size tier (default `oz`:
`default<O2>` plus `optsize`/`minsize`, internal linkage except `main`,
`globaldce`, two `iroutliner` passes; user `vela build/run` output stays
`default<O2>`; `-Dev` keeps O2 for the self-compile; the fixpoint compares both
generations' default-O2 IR). The tier has **not** halved the binaries: compiler
8,412,672→4,976,128 bytes (−40.85%), seed 2,719,827→1,767,303 bytes (−35.03%);
vela-pkg.exe 586,752→345,600 bytes (−41.1%; the script halving reduced the
size-tier artifact from 418,816 to 345,600, other tool binaries unchanged); and a
full steady-state size-tier build costs ~428s (~498s transitional; ~276s at O2);
`-Dev` 88s. `-Shards N` runs the full suite in N parallel shards (6-shard
full 570/0 ~136–181s cold vs ~496s/~500s serial measured at the old 546/487
suites) and **the Vela-only content-hashed build/test cache** (in `tools/build.vel`
since `f777fa3`, `build/cache`, 64-bit FNV double-hash keys including
`VELA_NO_OPT`/`VELA_STD`/`VELA_SELF`/the effective size tier, failures not cached,
`-Filter`/`-UpdateDigests` always run, `VELA_NO_CACHE=1` bypass). Warm
measurements (`team/scripts-core` branch, after the script rewrite):
`build\build.exe -Quiet` **0.78–1.1s**, full test suite **1.0s**, and the
unchanged PowerShell stage0 `tools\build.ps1 -Quiet` warm full build **3.3s**
(**not** 100×/2.5s); earlier `92714b4` measurements (0.548–0.611s median 0.56s,
`-TestOnly -Shards 6` 0.71–0.80s median 0.76s, `tests\run.ps1 -Quiet -Shards 6`
1.10s, 2.79–4.13s median 3.1–3.6s ~80–95×) are historical.
`-UpdateDigests`/`-Filter` stay serial. The current baseline is main `6590f11`:
full suite **570/0 (1,010 captures)**, IR fixpoint **54,736,467 bytes identical**,
checkrepo ok with **1,281 tracked files**, seed **1,767,303 bytes** (SHA-256
`DE0CFCD8...`), inflated `build/vela.exe` **4,976,128 bytes** (SHA-256
`D2DDA0D3...`). Hard targets (Python ease, safer than Rust, faster than C++, 100×
faster builds than rustc, high concurrency with low latency/footprint) remain
unmet/unverified; remaining boundaries (LLVM-C/OS ABI, precompiled seed stage0,
PowerShell stage0/gzip, MSVC/UCRT libraries, internal int bridges, `std.sys` x64
int-pointer externs) are not cleared. Script-source halving is **done**
(`88165cd` merged `team/scripts-core`, `6590f11` merged `team/scripts-pkg`):
`tools/build.vel` 815 lines/30,072 B (was 1,628/59,524 B), `tests/run_tests.vel`
406/15,167 B (was 994/36,359 B), `tools/check-repository.vel` 254/10,488 B (was
524/18,127 B), `tools/vela-pkg.vel` 1,242/44,007 B (was 2,490/89,666 B); total
5,636 lines/203,676 B → 2,717 lines/99,734 B (48.2% lines/49.0% bytes). **Not
code-volume halving**: pure code lines 4,744→2,698 (−43.1%), comments 572→19,
blank lines 320→0, indentation compressed to 2 spaces (known tradeoff); pkg
old/new exe all 60/60 fixture cases byte-identical (`pkg_cli` 70 assertions),
fixpoint 54,736,467, 570/0, checkrepo 1,281 tracked, and the self-referential
golden updated only `lex run_tests`/`parse run_tests` (263654113→332663025,
176696448→170784957). Small-tool halving is still limited by the static CRT
floor.

## Iteration

`for x in expr` drives a structural iterator protocol shared by arrays, `str` and
user structs: an iterator is a struct with `next(mut self) -> Step`, where `Step` is
an enum with one payload-free variant (done) and one single-payload variant (the
next value). A struct with `iter() -> I` is an iterable that returns a fresh
iterator. `for i in range(...)` keeps its own lowering. The protocol queries live
in `core`'s `type_info.vel` (`iter_*`) and are shared by resolver, checker, interpreter and
the LLVM backend; `std.iter` provides concrete iterators (`span`, `chars`,
`take_span`, `enumerate_span`, `fib`). There is no `yield`, comprehension or `with`
sugar yet. The full rules, limits and tests are in
[ITERATORS.zh-CN.md](ITERATORS.zh-CN.md).

## Tests

`tests/manifest.txt` is the only corpus list. Modes are `run`, `native`,
`interpret`, `refuse`, `refuse-interp`, `panic`, `ok`, `dumps` (lexer+parser
digests), `lex`, `parse`, and `fixpoint`. `tests/run_tests.vel` is the runner;
it tests `build/vela.exe` unless `VELA_SELF` names another compiler. The test
driver (`build\build.exe -TestOnly`, used by `tests/run.ps1`) creates
`tests/.work`, builds the runner and forwards flags; `tests/run.ps1` only makes
sure the driver exists. Cases whose manifest path is under `compiler/pkgs/`
(`ok`, `parse`, `fixpoint`) get `--pkg-context build/compiler-pkg-context.txt`
from the runner; the self-built compiler of the `fixpoint` case is copied to
`build/` before it is run (the DLL lives there). `-UpdateDigests` runs a digest-only pass that
regenerates lexer/parser digest locks and never writes `.out/.err` expectations.
`-Shards N` (`tests/run_tests.vel <shard> <count>`) hash-shards test paths,
keeps the fixpoint alone in the last shard and gives each shard its own capture,
summary and `.done`; `tools/build.vel` generates the batches, launches them in
the background, waits and aggregates the logs. `-UpdateDigests`/`-Filter` remain
serial. Current full suite: **570/0 (1,010 captures)**. The test driver reuses the
content-hashed test cache by default (`VELA_NO_CACHE=1` bypasses; failures are not
cached; `-Filter`/`-UpdateDigests` always run).

## Deliberate removals

The repository contains no editor plugin, GUI or IDE demo, historical research
plans, one-off probe drivers, old C backend, or compatibility aliases for its
commands. The repository check is Vela (`tools/check-repository.vel`, launched
by `tools/check-repository.ps1`); it guards against oversized artifacts.
Remaining prototype language semantics (overloaded string `+`, f-string lowering,
variadic `print`, `async/await`, `errdefer`) are recorded as redesign work in
[REDESIGN.md](REDESIGN.md), not as architecture features. `parallel for` and
`pure` have been removed from the compiler source, runtime and bootstrap seed.
The generated C bootstrap compiler and the old-emitter C seed path were removed
as well; the seed is now a native LLVM-built compiler binary.
