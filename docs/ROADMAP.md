# Vela roadmap and measurement targets

Vela is a new language. It does not owe compatibility to the 0.1 prototype. This
roadmap replaces the old stream notes and session logs with three owner-level
goals and the gates needed to say whether they are true.

## 1. Owner targets

| Target | Meaning | Current status |
|---|---|---|
| Runtime faster than C++ | On a declared workload, machine and optimisation level, Vela's native code beats an equivalent C++ program. Ties, losses and variance are reported. | **Not yet measured in this tree.** No performance claim is made here. |
| Safety at least comparable to Rust | Safe Vela cannot cause memory unsafety or silent undefined behaviour: checked indexing/overflow/conversion, no null or raw-address access in safe code, no use-after-free, and an audited FFI boundary. | **Target, not certified.** The language still contains prototype escape cases that must be removed in 0.2. |
| Compile speed 100× faster than Rust | On matched source/toolchain/workload and hardware, Vela compilation wall time is 100× lower than rustc. | **Aspirational target.** No matched measurement exists yet. |

The 100× target is not a slogan. If the matched baseline shows a smaller gap, the
number is reported as smaller; only a reproducible result with the protocol below
counts.

## 2. Measurement protocol

- **Runtime**: state CPU, RAM, OS, LLVM version, optimisation level, exact source
  revisions, input sizes, thread count and warm/cold runs. Report median, best
  and worst. Compare identical algorithms and checked/checked or unchecked/
  unchecked semantics; do not compare Vela's checks with unchecked C++ silently.
- **Compile time**: report cold and warm builds separately, compiler versions and
  flags, source line counts, front-end vs LLVM/LTO time, and the exact command.
  Rust comparison must compile an equivalent program with the same optimisation
  and output target. 100× is the target, not a current measurement.
- **Safety**: each claim names a refusal case, expected diagnostic, and whether
  the interpreter and LLVM product both enforce it. Unsafe FFI usage is counted
  separately and never described as safe code.
- Results live next to the benchmark or in a dated report with raw timings.
  Documentation summaries link to raw data; they are not measured in prose.

## 3. Milestones

### P0 — Repository and native backend (this tree)

- Standard language-repository layout: `compiler/`, `runtime/`, `stdlib/`,
  `tests/`, `benchmarks/`, `tools/`, `docs/`.
- IDEA plugin, GUI/IDE demos, research scripts, historical plans and old C
  backend removed. No compatibility aliases for removed commands.
- LLVM is the only native backend. Build checks the LLVM IR fixpoint between two
  compiler generations; tests require interpreter and LLVM agreement.
- Bootstrap C is only a checked-in bootstrap snapshot, not a code generator.

### P1 — Language 0.2 specification (next)

- Turn [REDESIGN.md](REDESIGN.md) into normative syntax and type rules.
- Specify generics, traits, modules, `Result`/`?`, `str`/`String`, formatting and
  `Writer` APIs before implementation.
- Write positive and negative conformance cases for those rules.

### P2 — Clean front end and removal of prototype special cases

- Implement generic/trait type checking, complete call/assignment checking and
  real module visibility.
- Remove (no shims): overloaded string `+`, lexer-lowered f-strings and
  `to_str`, variadic builtin `print`, `errdefer`, unsafe `addr` in safe code,
  and `parallel for` until a sound concurrency model exists.
- `async/await` leaves core syntax; threading/executors return as library APIs
  with ownership/sharing rules.

### P3 — Vertical standard-library slice

- `str` (immutable UTF-8 view) and owning `String`/builder with explicit
  allocator context.
- Typed interpolation/formatting driven by traits; `io.Writer` and `println`
  as library functions rather than compiler type switches.
- Migrate compiler and stdlib as first users; update examples and goldens in the
  same change.

### P4 — Performance and safety evidence

- Add repeatable runtime benchmarks versus C++ with recorded results.
- Add compiler throughput benchmarks versus rustc with cold/warm breakdown.
- Grow the safety corpus around the new semantics; test both executors and all
  back-end paths. Report targets honestly until gates pass.

## 4. Non-goals

- Editors, IDEA plugins, GUI demos or IDE integration in this repository.
- Preserving 0.1 prototype syntax or a second C backend.
- Adding public library features as compiler builtins or special-case type
  checks.
- Claiming Rust-level safety, C++-beating runtime, or 100× compile speed from
  documentation edits or cherry-picked samples.
