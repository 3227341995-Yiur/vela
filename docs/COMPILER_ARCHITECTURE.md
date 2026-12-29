# Vela compiler architecture: from a spliced source to modules and packages

Companion to [COMPILER_ARCHITECTURE.zh-CN.md](COMPILER_ARCHITECTURE.zh-CN.md)
(this file is a shorter English summary). Current baseline: `main 2d84e00`
(2026-12-29, final Phase 3b tree); the historical audit baseline in section 1 is
`main 63df312` (before the split). Related: [ARCHITECTURE.md](ARCHITECTURE.md),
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
`name$<file>`); no re-export/glob/`pub(crate)`/const items/globals; extern C
declarations cannot cross modules; fixed table caps (`SRC_MAX 512`,
`LDECL_MAX 4096`, `NODE_MAX 262,144`, ...); `main` belongs to the root file.
The old seed could not build package-owned imports by itself: its `build`
re-entered `emit-llvm` without `--pkg-context`, and `--out` package builds
skipped the `.ll` that decided `LLVM-C.lib` linking. Both were driver issues,
fixed in Phase 1.

## 3. Target package DAG (`compiler/`, 8 packages)

```text
core (state, support, modreg, tables, type_info)   lexer (+bin vela-lexer)   llvm_shim (LLVM-C)
   ^          ^             ^            ^              ^                         ^
   |          |             |            +-- syntax <---+                         |
   |          |             +-------------- sema (generics, resolver, checker)   |
   |          |                             ^        |                           |
   |          +-------------------------- interp     |                           |
   +-------------------------------- llvm_backend ---+---------------------------+
                                            ^
                                         driver (driver, dump, pkgctx; bin vela)
```

| package | deps | role |
|---|---|---|
| `core` | — | shared data model/pools/`VM`/accessors, diagnostics, loader declaration registry, symbol-table lookups, type queries |
| `lexer` | — | text → tokens; standalone `vela-lexer` bin |
| `syntax` | core, lexer | tokens → AST (`nd`), type records (`ty`) |
| `sema` | core, lexer, syntax | generics monomorphization, resolver, checker; entries `gen_expand`, `resolve_module`, `ck_module` |
| `interp` | core, sema | interpreter, debugger, async/task executor |
| `llvm_shim` | — | **llvm-sys**: 130 `unsafe extern c def` (123 LLVM-C + 7 `vela_*` raw-memory helpers) + 130 thin `llvm_c_*` wrappers; 92 Vela `unsafe def vshim_*` (87 `pub`; 46 `pub` in the root, 41 `pub` + 5 internal in `shim_helpers.vel`); state handle `sh` passed explicitly; the driver has one `_exit` extern |
| `llvm_backend` | core, llvm_shim | lowering, ABI, generated `vl$*` runtime helpers; entries `ll_emit_ir`, `ll_emit_object` |
| `driver` | core, lexer, syntax, sema, interp, llvm_backend | CLI, module loader, module registry use, `--pkg-context`, build/link; bin `vela` |

Package rules: acyclic; only `driver` knows every stage; `llvm_backend` must
not import `sema`/`interp`/`driver`; within-package modules are part of the
package (core = 5 modules, sema = 6, driver = 3 + bin entry), not separate
packages — splitting by responsibility, not by file count. FFI: `llvm_shim` is
the compiler's only FFI package (`llvm_c.vel` holds all 130 extern declarations
— 123 LLVM-C + 7 `vela_*` raw-memory helpers — plus one thin `llvm_c_*` wrapper
each). Stdlib's **47** `unsafe extern c def`
(mem 15, net 18, sync 9, thread 3, fs 2) were isolated by task-37 (merged
`765ebc9`): they all live in `library/std/src/sys/windows.vel`, business
modules (net/mem/sync/thread/fs) call the safe typed `std.sys` facade and have
no externs/unsafe. `std.sys` is a stdlib module tree, not yet a `vela.pkg`
package; `std.mem` remains raw-address and the sync channel handle stays an
`int` heap token (see docs/FFI_SYS_BOUNDARY.zh-CN.md). The open FFI debt is
the compiler's LLVM-C int-pointer ABI and the full pointer/memory model.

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
`llvm_c.vel` 661. Vela cannot import `unsafe extern c def` declarations, so
`llvm_c.vel` holds all 130 extern declarations (123 LLVM-C + 7 `vela_*`) and one
thin `pub unsafe def llvm_c_*` wrapper per extern; the rest of the shim calls
the wrappers.
External consumers import from the submodule that defines the name
(`sema.check_helpers.ck_fits_kind`, `syntax.parse_base.new_node/ty_add`,
  `llvm_shim.shim_helpers` for its public `vshim_*`; current 41). SCC exceptions with allowances:
`lower_expr.vel` 2,163 (2,300), `interp_exec.vel` 2,202 (2,300),
`parse_grammar.vel` 2,072 (2,200); not-yet-split `generics.vel` 2,125 (2,200)
and `resolver.vel` 2,022 (2,100). Remaining Phase 3 work: refactor those SCCs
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
  `compiler/pkgs/<name>/{vela.pkg, src/}` and a committed `compiler/vela.lock`;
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
  `vela.pkg` package), add package-graph checks and incremental/parallel
  compilation (currently none).
- **Verification on the final Phase 3b tree (including the checker consistency fix and vela-pkg array-buffer fix):** `vela
  check compiler --locked` (8 packages, both bins), IR fixpoint **51,378,068
  bytes identical**, seed **2,564,457 bytes** (SHA-256
  `397823F3CD84DCCE877DAA82BAEA6C0D1F34AA5D64D08DB85CBCDF3BD72AE502`,
  inflated 7,933,440 bytes SHA-256
  `CF9F1F5C95154726B78658EAEB11BF7018CF95FD8D5F508873B7563A2FEB27ED`),
  package `--out` build smoke, full suite **462/0 (870 captures)**, checkrepo ok
  (**1,056 tracked files**; `compiler/pkgs` layout + line ratchet). Earlier
  milestones: Phase 3c 51,317,458 / seed 2,561,787 (`3026913A...`); Phase 3b
  51,290,871 / seed 2,560,859 (`5BC9178F...`); Phase 3a 51,229,561 / seed
  2,558,972 (`6811AFE5...`); first package workspace 51,230,027 / seed
  2,553,854 (`31A26121...`).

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
- Whole-program compilation only; fixed pool caps; no incrementality or parallel
  compilation. Five modules are still >2,000 lines: `interp_exec.vel` (2,202),
  `lower_expr.vel` (2,163), `generics.vel` (2,125), `parse_grammar.vel` (2,072),
  `resolver.vel` (2,022); the first, second and fourth are single SCC clusters.
  `shim_helpers.vel` 119 / `ir_builder.vel` 101 / `rt_io_os.vel` 51 `pub def`
  show the widened intra-package `pub` surface.
- The compiler's `llvm_shim` still uses the x64 `int` pointer ABI and explicit
  `sh` state handle (typed `llvm-sys` not done); the full pointer/memory model
  (safe `&T`/`&mut T`, lifetimes/NLL, `Drop`; typed raw pointers with
  provenance/bounds; array/`str`/`bytes` slice views; closing `std.mem` raw
  addresses) is task-25, paused and unfinished. `std.sync`/`std.thread` rework is
  task-38; memory behaviour/stdlib audit task-39; complete language design
  baseline task-40.
- `tests/manifest.txt` compiler-source cases depend on
  `build/compiler-pkg-context.txt` produced by a build; `dumps vm` now digests
  the merged multi-module AST, so its recorded digest changed.
