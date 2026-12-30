# Vela compiler architecture: from a spliced source to modules and packages

Companion to [COMPILER_ARCHITECTURE.zh-CN.md](COMPILER_ARCHITECTURE.zh-CN.md)
(this file is a shorter English summary). Current baseline: `main 6590f11`
(2026-12-30): typed `llvm_sys` (I-06/I-07 first slice; now 129 LLVM-C externs),
safety-api (stdlib unsafe boundaries and typed Channel), the safe-reference first
and second slices (`c79dbc7`/`de21926`; task-25 still in_progress/incomplete),
task-39's linear stdlib builders, the Vela-only content-hashed build/test cache
(`f777fa3`), the toolchain size tier (`01d8e3f`/`74d2b61`/`37a996e`/`92714b4`,
binaries not halved) and the script-source halving (`88165cd`'s
`team/scripts-core`, `6590f11`'s `team/scripts-pkg`; total lines/bytes halved,
but not code-volume halving) are all in; full suite **570/0 (1,010 captures)**,
fixpoint **54,736,467 bytes**, checkrepo **1,281 tracked files** — see the end of
[COMPILER_ARCHITECTURE.zh-CN.md](COMPILER_ARCHITECTURE.zh-CN.md). The historical
audit baseline in section 1 is `main 63df312` (before the split); the Phase 1–3b
numbers (8 packages, 462/0, 51,378,068-byte fixpoint) are kept as history.
Related: [ARCHITECTURE.md](ARCHITECTURE.md),
[PACKAGES.zh-CN.md](PACKAGES.zh-CN.md),
[SELFHOST_CLOSURE.zh-CN.md](SELFHOST_CLOSURE.zh-CN.md).

## 1. What the spliced tree was

- `compiler/src` had 13 `.vel` files, **44,267 lines / 1,803,288 bytes**, with
  **0 `import`s and 0 `pub`s**. Every top-level name was globally visible.
- `tools/link-compiler.vel` (178 lines) concatenated `lexer[0..#driver)` +
  `state, parser, generics, resolver, checker, interpreter, type_info,
  llvm_shim, llvm_backend, dump, pkgctx, driver` into the generated
  `build/compiler.vel`. The `# driver` marker both cut out the standalone
  lexer's own `main`/`dump_tokens` and hid the only two cross-file name
  duplicates (`main`, `dump_tokens`) from the loader.
- Vela has **no globals** and a struct cannot hold an array, so all shared
  state is threaded as `mut` parameters: `mem` (`Array[int, 4,429,824]`),
  `nd` (2,621,440 words), `ty` (1,048,576), `tk`, `tkf`/`flt`, and the
  interpreter pools. `state.vel` owns every offset and the positional 57-field
  `VM` struct; it is the de-facto session used by 9 files (~5,077 references).
- Hidden cross-file edges were real coupling, not optional tidying:
  `llvm_backend → state` 142 symbols/1,326 uses, `→ llvm_shim` 87
  functions/1,433 calls, `→ interpreter` (`trap` 180, `is_array` 23, ...);
  `checker → state` 154/1,634; `resolver → state` 187/821; `interpreter → state`
  139/665. If each file simply became a module, imports would be rejected as
  cycles (`checker↔resolver`, `resolver↔interpreter`, `checker↔interpreter`,
  `resolver↔type_info`, `type_info↔interpreter`, `driver↔generics`, ...). The
  root cause was shared helpers living in the first file that needed them.

## 2. What Vela modules/packages actually support (probed on the baseline)

File = module; default private; `pub` on top-level def/struct/enum/trait,
`pub` fields/methods of a struct, and `pub unsafe def`; `import M as a` and
`from M import x as y`; package-qualified imports through `--pkg-context`;
`pub` checks on every imported kind; multi-file programs compile on both the
interpreter and LLVM paths; import cycles, duplicate top-level names and a
second `main` are refused. Real limits: whole-program compilation only (all
imported modules are merged into one program and names are mangled
`name$<file>`); no re-export/glob/`pub(crate)`/const items/globals; fixed table
caps (`SRC_MAX 512`, `LDECL_MAX 4096`, `NODE_MAX 262,144`, ...); `main` belongs
to the root file. (Historical baseline note: `unsafe extern c def` declarations
are now module-private in multi-file programs and cannot be imported or called
by bare name from other modules unless `pub`; C prototype naming and symbol
restoration were completed with the llvm-abi slice.)
The old seed could not build package-owned imports by itself: its `build`
re-entered `emit-llvm` without `--pkg-context`, and `--out` package builds
skipped the `.ll` that decided `LLVM-C.lib` linking. Both were driver issues,
fixed in Phase 1.

## 3. Current package DAG (`compiler/`, 9 packages)

```text
core (state, support, modreg, tables, type_info)   lexer (+bin vela-lexer)
   ^          ^             ^            ^              ^
   |          |             |            +-- syntax <---+
   |          |             +-------------- sema (generics, resolver, checker)
   |          |                             ^        |
   |          +-------------------------- interp     |
   +-------------------------------- llvm_backend ---+
              (core + llvm_shim)          ^
                                         driver (driver, dump, pkgctx; bin vela)
                                               |
                                  llvm_shim -> llvm_sys (leaf)
```

| package | deps | role |
|---|---|---|
| `core` | — | shared data model/pools/`VM`/accessors, diagnostics, loader declaration registry, symbol-table lookups, type queries |
| `lexer` | — | text → tokens; standalone `vela-lexer` bin |
| `syntax` | core, lexer | tokens → AST (`nd`), type records (`ty`) |
| `sema` | core, lexer, syntax | generics monomorphization, resolver, checker; entries `gen_expand`, `resolve_module`, `ck_module` |
| `interp` | core, sema | interpreter (incl. `interp_ref.vel` for references), debugger, async/task executor |
| `llvm_sys` | — | **typed LLVM-C bindings** (leaf, zero dependencies): 12 opaque empty-struct handle types, **129 private `unsafe extern c def`** (checked against the LLVM 23.1.1 headers; the old 130/123 counts were wrong; 125 at llvm-abi, the size tier added `LLVMGetFirstFunction`/`LLVMGetNextFunction`/`LLVMCountBasicBlocks`/`LLVMGetValueName2` for `iroutliner`) + 129 typed `pub unsafe def llvm_c_*` wrappers; `vela_mem.vel` holds the 7 `vela_*` raw-memory helpers (`vela_mem_*`, still int addresses) |
| `llvm_shim` | llvm_sys | Vela adapter: `llvm_shim.vel` + `shim_helpers.vel` are 92 `unsafe def vshim_*` (87 `pub`); `abi_bridge.vel` is the **only** layer converting the internal int handle table/state block (`sh`) to typed handles (`ptr_from_int`/`ptr_to_int` only there; 129 `sh_llvm_c_*` forwarders + `sh_out_int`); `llvm_c.vel` is deleted |
| `llvm_backend` | core, llvm_shim | lowering, ABI, generated `vl$*` runtime helpers; entries `ll_emit_ir`, `ll_emit_object`; does not depend on `llvm_sys` |
| `driver` | core, lexer, syntax, sema, interp, llvm_backend | CLI, module loader, module registry use, `--pkg-context`, build/link; bin `vela`; one private `_exit` raw extern |

Package rules: acyclic; only `driver` knows every stage; `llvm_backend` must
not import `sema`/`interp`/`driver`; within-package modules are part of the
package (core = 5 modules, sema = 6, driver = 3 + bin entry), not separate
packages — splitting by responsibility, not by file count. FFI: `llvm_sys` is
the only package with LLVM-C raw externs (129, all typed and private);
`llvm_shim`/`llvm_backend`/other packages have 0 raw externs; the driver keeps
one private `_exit`. In multi-file programs non-`pub` `unsafe extern c def`
declarations are module-private (`name$<file>`, the back end strips the suffix
when emitting the C symbol), so other modules cannot import or call them by bare
name. Stdlib's **47** `unsafe extern c def` (mem 15, net 18, sync 9, thread 3,
fs 2) were isolated by task-37 (merged `765ebc9`): they all live in
`library/std/src/sys/windows.vel`; business modules have 0 externs and call the
typed `std.sys` facade. The safety-api slice (`7ea5821`) then made `std.mem`'s
raw-address entry points (`block/release/load_i64/store_i64/load_byte/
store_byte/copy/fill`), the matching 8 `std.sys.mem_*`, `std.bytes` raw access
(`text_at/store_text/load_u8/store_u8/append_bytes`), the sync `Channel`/
mutex/condvar codecs and `channel_free/mutex_free/condvar_free`, `mutex_unlock`,
`condvar_wait`, `thread.join`, `net.shutdown` `unsafe def`; `Buffer` is
move-only; `Channel` is an opaque typed handle (private int raw, no safe
codec). `std.sys` is still a stdlib module tree, not a `vela.pkg` package and
Windows-only; unsafe internals still have no runtime checks. The open FFI debt
is the `llvm_shim` internal int handle table/state block, `abi_bridge.vel`, the
7 `vela_mem_*` int addresses, `std.sys`'s 47 externs on the x64 int-pointer ABI,
and the full safe-reference/lifetime/Drop model (task-25 in_progress).

**Phase 3 first slice (delivered):** `llvm_backend` (15,748 lines) is now
`lg.vel` (332) + 10 modules: `llvm_backend.vel` (lib root, 1,231),
`lower_expr.vel` (2,162), `lower_stmt.vel` (1,736), `emit_misc.vel` (597),
`emit_async.vel` (1,706), `rt_async.vel` (1,748), `rt_support.vel` (1,293),
`rt_helpers.vel` (1,757), `rt_io_os.vel` (1,745), `ir_builder.vel` (1,617).
The partition is the SCC condensation of the 361-def call graph in topological
order (callers first), then greedy 1,750-line chunks — prefix/family cuts
would create import cycles. Every module is ≤ 2,000 lines except
`lower_expr.vel`, which is one 20-function strongly connected cluster
(`ll_expr ↔ ll_call_expr`, async-call/combinator emission); it has a
transitional allowance of 2,300 until its call shape is refactored.

**Phase 3b (delivered):** the remaining monoliths were split the same way:
`checker` (5,811) → `checker.vel` 1,742 (root, `ck_module`), `check_own.vel`
1,562, `check_async.vel` 1,764, `check_helpers.vel` 789; `interpreter` (5,169)
→ `interpreter.vel` 142 (root, `run_main`/`dbg_exit`), `interp_exec.vel` 2,202
(one 23-function SCC), `interp_values.vel` 1,752, `interp_tables.vel` 1,115;
`parser` (3,678) → `parser.vel` 219 (root, `parse_module`), `parse_grammar.vel`
2,072 (one 32-function SCC), `parse_base.vel` 1,411 (`new_node`/`ty_add`);
`llvm_shim` (3,562) → `llvm_shim.vel` 1,793 (root), `shim_helpers.vel` 1,654,
`llvm_c.vel` 661 (historical Phase 3b split; the llvm-abi slice later moved those
declarations to the new `llvm_sys` package — `llvm_sys.vel` 125 typed LLVM-C (129 since the size tier)
externs + wrappers, `vela_mem.vel` 7 `vela_*` helpers — and replaced
`llvm_c.vel` with `abi_bridge.vel`, the only int-handle/state-block <-> typed
handle conversion layer; the rest of the shim calls `sh_llvm_c_*`).
External consumers import from the submodule that defines the name
(`sema.check_helpers.ck_fits_kind`, `syntax.parse_base.new_node/ty_add`,
  `llvm_shim.shim_helpers` for its public `vshim_*`; current 41). SCC exceptions with allowances (line counts at `c79dbc7`, historical):
`lower_expr.vel` 2,296 (2,300), `interp_exec.vel` 2,300 (2,300),
`parse_grammar.vel` 2,109 (2,200); not-yet-split `generics.vel` 2,167 (2,200)
and `resolver.vel` 2,058 (2,100). Remaining Phase 3 work: refactor those SCCs
below 2,000, split generics/resolver, tighten import/pub precision and the
widened intra-package `pub` surfaces (`ir_builder.vel` 101, `rt_io_os.vel` 51,
`shim_helpers.vel` 119; no `pub(package)` exists).

## 4. Migration and gates

- **Phase 1 (delivered):** 25 shared helpers moved to `support`/`modreg`/
  `tables`/`type_info`/`state`; every module gets real `from ... import ...`
  and minimal `pub`; lexer's `# driver` tail becomes `lexer_main.vel`;
  `tools/link-compiler.vel` deleted; `tools/build.vel` builds the module tree
  directly; driver fixes (`--pkg-context` for `parse`/`emit-llvm`, source-text
  LLVM-C detection instead of a second `emit-llvm` subprocess); manifest/digests
  updated; seed regenerated.
- **Phase 2 (delivered):** `compiler/vela.pkg` workspace with 8 members under
  `compiler/pkgs/<name>/{vela.pkg, src/}` (now 9 members after llvm-abi added
  `llvm_sys`) and a committed `compiler/vela.lock`;
  cross-package imports are package-qualified; `driver`'s `main` is the bin
  entry `src/main.vel` calling `vela_main()`; build uses `vela check compiler`
  through `vela-pkg` to obtain the context, compiles the bin, checks the IR
  fixpoint, then smoke-builds the compiler with the promoted compiler through
  the package `--out` path; tests pass `--pkg-context` for compiler-package
  parse/fixpoint cases; `check-repository` requires `compiler/pkgs` and enforces
  a module line-count ratchet (2,000 lines default; explicit transitional
  allowances for `lower_expr.vel`/`interp_exec.vel` 2,300, `parse_grammar.vel`/
  `generics.vel` 2,200 and `resolver.vel` 2,100; allowlisted files may not grow).
- **Phase 3 remainder and Phase 4 (not done; task-36 as a whole is in_progress):**
  refactor the three strongly connected clusters below 2,000, split
  `generics`/`resolver`, remove the remaining line-count allowances, reduce
  shared VM/table/global state, tighten `pub`/imports beyond the lexical scan
  (`VM`/`Ctx`/`LG` fields are all `pub`; no `pub(package)` exists), migrate
  std/tools and the repo root to packages (`std.sys` is the FFI layer inside std
  after task-37, but it is still a std module, Windows-only, not a standalone
  `vela.pkg` package), add package-graph checks and module-level incremental/
  parallel compilation (currently none beyond the build/test cache).
- **Current verification (main `6590f11`, 2026-12-30, after safe-refs second
  slice, the build/test cache, the size tier, script-source halving and its
  cache-key fix merged with llvm-abi, safety-api, ptr-model, task-39 slice and
  task-40):** `vela
  check compiler --locked` (9 packages, both bins); IR fixpoint **54,736,467
  bytes identical** (both generations' default-O2 IR); full suite **570/0 (1,010
  captures, incl. `selfhost_fixpoint`; 11 run + 42 refuse reference cases)**;
  checkrepo ok (**1,281 tracked files**; `compiler/pkgs` layout + line ratchet);
  seed **1,767,303 bytes** (SHA-256
  `DE0CFCD8C6CCA5795E78EEC64481C617B48C74407267211E2D5F3FD21D217D4D`), inflated
  `build/vela.exe` **4,976,128 bytes** (SHA-256
  `D2DDA0D37EBD3BACDAA2E45DDFD20D692F87B934FE41CDEC17DB76A2627E57E5`),
  inflate/repack round-trip hashes match and steady-state regeneration is
  reproducible. Size tier (default `oz`, binaries not halved): compiler
  8,412,672→4,976,128 B (−40.85%), seed 2,719,827→1,767,303 B (−35.03%),
  build.exe 217,600→195,584, vela-pkg.exe 586,752→**345,600 B** (−41.1%; the
  script halving reduced the size-tier artifact from 418,816 to 345,600, other
  tool binaries unchanged), check-repository.exe 180,224→172,544, run_tests.exe
  209,408→191,488, vela-lexer.exe 270,848 unchanged; steady-state full build
  ~428s (~498s transitional; ~276s at O2); `-Dev` 88s. Warm content-hashed cache
  (Vela only, `build/cache`; `team/scripts-core` branch after the script
  rewrite): `build\build.exe -Quiet` **0.78–1.1s**, full test suite **1.0s**;
  unchanged PowerShell stage0 `tools\build.ps1 -Quiet` warm full build **3.3s**
  (not 100×/2.5s). Earlier `92714b4` measurements (0.548–0.611s median 0.56s,
  `-TestOnly -Shards 6` 0.71–0.80s, `tests\run.ps1 -Quiet -Shards 6` 1.10s,
  2.79–4.13s ~80–95×) are historical. Script-source halving (`88165cd`/`6590f11`):
  `tools/build.vel` 815 lines/30,072 B, `tests/run_tests.vel` 406/15,167 B,
  `tools/check-repository.vel` 254/10,488 B, `tools/vela-pkg.vel` 1,242/44,007 B;
  total 5,636 lines/203,676 B → 2,717 lines/99,734 B (48.2% lines/49.0% bytes);
  not code-volume halving (pure code lines 4,744→2,698 −43.1%; comments 572→19,
  blank 320→0, 2-space indent). Verified: pkg old/new exe all 60/60 fixture cases
  byte-identical (`pkg_cli` 70 assertions), multiple filter sets match the old
  `build.vel` output, `-Dev`/`VELA_SIZE_OPT=off` cache keys miss/hit correctly,
  batch temp files under `build\_*.bat`; self-referential golden updated only
  `lex run_tests`/`parse run_tests` (263654113→332663025,
  176696448→170784957), other 60 digests unchanged.
  **Historical milestones (preserved):** Phase 3b tree 462/0 (870 captures),
  fixpoint 51,378,068, seed 2,564,457, 1,056 tracked; ptr-model 480/0 (895
  captures), 52,008,016, seed 2,592,803; llvm-abi 487/0 (904 captures),
  52,067,667, seed 2,593,107; safety-api 517/0 (935 captures); safe-refs
  546/0 (974 captures), 54,242,435, seed 2,693,851; safe-refs second slice and
  cache 570/0 (1,010 captures), 54,736,467, seed 1,767,303 (size tier).
  Earlier Phase 3 milestones:
  51,317,458 / seed 2,561,787 (`3026913A...`); Phase 3b 51,290,871 / seed
  2,560,859 (`5BC9178F...`); Phase 3a 51,229,561 / seed 2,558,972
  (`6811AFE5...`); first package workspace 51,230,027 / seed 2,553,854
  (`31A26121...`).

Seed order matters: the old seed cannot build package-qualified imports, so
Phase 1's module-only tree (built with the old seed, with the driver fixes) is
the compiler that is repacked as the seed; that seed then builds the package
tree. Roll back source and seed together through git; do not keep
`build/compiler.vel` as a fallback.

## 5. Honest gaps

- `VM`/`Ctx` fields are all `pub` (cross-module reads/writes; `Ctx` is
  positionally constructed outside its module); no `pub(crate)` exists.
- Import/pub sets are generated from identifier occurrences (strings/inline
  comments may widen them); tighten via resolved references next.
- Package contexts depend on matching path spelling between context roots and
  importer paths; `run`/`debug` do not accept `--pkg-context`.
- Whole-program compilation only; fixed pool caps; no module-level incremental
  compilation or parallel compilation/parallel lowering. The Vela-only
  content-hashed build/test cache (`f777fa3`, `tools/build.vel`, `build/cache`)
  caches build/test stages driven by `build.vel` (keys include `VELA_NO_OPT`/
  `VELA_STD`/`VELA_SELF`/the effective `VELA_SIZE_OPT` tier; failures not
  cached; `-Filter`/`-UpdateDigests` always run; `VELA_NO_CACHE=1` bypasses), but
  it is not module-level incremental compilation and there is no stdlib/
  front-end cache. Five modules are still >2,000 lines: `interp_exec.vel`
  (2,300), `lower_expr.vel` (2,296), `generics.vel` (2,167), `parse_grammar.vel`
  (2,109), `resolver.vel` (2,058); the first, second and fourth are single SCC
  clusters. `shim_helpers.vel` 119 / `ir_builder.vel` 101 / `rt_io_os.vel` 51
  `pub def` show the widened intra-package `pub` surface (line counts at
  `c79dbc7`; the Chinese appendix records the current `6590f11` baseline).
- The typed `llvm_sys` first slice is in (129 typed LLVM-C externs, 12 opaque
  handles, `vela_mem.vel` 7 helpers, module-private raw externs, C prototype
  naming; the size tier added `LLVMGetFirstFunction`/`LLVMGetNextFunction`/
  `LLVMCountBasicBlocks`/`LLVMGetValueName2`, 125→129); the `llvm_shim` internal
  handle table/state block and `abi_bridge.vel` still use the x64 `int` pointer
  ABI and explicit `sh` state handle (I-06/I-07 complete items open). The
  safe-reference first slice (`c79dbc7`: `&T`/`&mut T`, `&place`, `*r`
  read/write, conservative lexical borrow checking, interpreter `interp_ref.vel`
  + LLVM parity) and second slice (`de21926`: returned references with
  single-input lifetime elision, `&*r`/`&mut *r` reborrowing, `*r += v`, methods
  through references; 11 run + 42 refuse tests) are merged, but **task-25
  remains in_progress/incomplete**: NLL/last-use analysis, explicit lifetime
  parameters (`'a`), multi-input reference disambiguation, reference fields/
  structs/enums/arrays/closure/global aggregates, methods returning references,
  references<->raw pointer/FFI, Send/Sync/async references, `Drop`/partial
  moves, provenance/bounds/UB detection and array/`str`/`bytes` slice views (only
  `str` `s[a:b]`/`s[a:]`) are missing; borrows are root-binding granular. Safe
  references remain conservative; do not claim "safer than Rust". Typed raw
  pointers now cover all pointees but still carry no provenance.
  `std.sync`/`std.thread` rework is task-38 (safety-api only made raw address/
  codec/free/unlock/wait/join/shutdown `unsafe def` and `Channel` an opaque
  typed handle; no RAII/Drop/guard, `Mutex<T>`+poisoning, Send/Sync, generic
  channels, typed thread spawn or M:N); task-39 linear builders are only a first
  slice (runtime `ll_concat_into` malloc still not released, other std copying/
  allocation limits open); task-40 language design baseline is complete
  (`7a21b21`: 11 domains/241 mechanisms, P0 42/P1 140/P2 59, 19 proposals) but
  macros/cfg/const eval/`import *`/re-export/`pub(crate)`/module interfaces/
  full traits/slices remain unimplemented; task-19 has `-Dev`/`VELA_NO_OPT`/
  `-Shards N`, the content-hashed build/test cache and the size tier, but warm
  full builds through the unchanged PowerShell stage0 take **3.3s** (not 100×/
  2.5s), cold size-tier builds cost ~428s, the size tier did not halve the
  binaries, the script-source halving is **done** (`88165cd`/`6590f11`: total
  5,636 lines/203,676 B → 2,717 lines/99,734 B, 48.2% lines/49.0% bytes; not
  code-volume halving — pure code lines 4,744→2,698 −43.1%, comments 572→19,
  blank 320→0, 2-space indent), small-tool
  halving is limited by the static CRT floor, and the 100× rustc target is
  untested/unmet.
- `tests/manifest.txt` compiler-source cases depend on
  `build/compiler-pkg-context.txt` produced by a build; `dumps vm` now digests
  the merged multi-module AST, so its recorded digest changed.
