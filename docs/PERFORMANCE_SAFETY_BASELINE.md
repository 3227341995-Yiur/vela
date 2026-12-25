# Vela performance and memory-safety baseline (2026-12-25)

This report records measured facts for branch `team/perf`, not targets. It does
**not** show that Vela is faster than C++ or safer than Rust: on the workloads
below the optimized Vela code still trails or merely ties the C++ twins, and
ownership/lifetime checking is not present in this tree (see §5). Raw output
for every claim is in [`benchmarks/results/`](../benchmarks/results/).

Measured optimized tree: commit `c373a4696a419e3fe6af82a66da19ec7ef45416d`
(code commit `0eb2b9618057fb28aa062706dbc030d1cb646bb9`, merge
`9aa8c8c5645f6724d5a08088675d7230e2be659c` of current main `573d6d3`, digest
commit `c373a46`). Baseline is `691819c` built in a detached worktree.

## 1. What changed (the real optimization)

The LLVM backend emitted its IR directly to an object. There was no IR
optimization pipeline: every local stayed in an alloca, every operator was its
own instruction, and the only simplification was the target code generator's
own instruction selection. `-O2` is the release setting used for the C++ twins,
so the comparison was also not release-for-release.

The fix is one module pass pipeline at the existing LLVM boundary:

* [`runtime/vela_llvm_shim.h`](../runtime/vela_llvm_shim.h) declares
  `vshim_optimize_module(module) -> i32`.
* [`runtime/vela_llvm_shim.c`](../runtime/vela_llvm_shim.c) verifies the module,
  then runs `LLVMRunPasses(module, "default<O2>", target_machine, options)` (the
  same pipeline `opt -passes=default<O2>` selects), disposes the options and
  reports LLVM's own message on failure. It is a general LLVM pass pipeline, not
  a benchmark-specific lowering.
* [`compiler/src/llvm_shim.vel`](../compiler/src/llvm_shim.vel) is regenerated
  from the header (`tools\gen-shim-decls.ps1 -Check` passes, 97 declarations).
* [`compiler/src/llvm_backend.vel`](../compiler/src/llvm_backend.vel) calls the
  pipeline through `ll_optimize` after `ll_build` in both `ll_emit_ir` and
  `ll_emit_object`. `emit-llvm` therefore shows post-optimization IR and the
  object is emitted from the same module.
* [`compiler/bootstrap/vela.c`](../compiler/bootstrap/vela.c) was regenerated
  from the merged compiler source and rebuilt. Cold build, source link, seed
  compile, second generation and the byte-for-byte IR fixpoint all pass.

No check is switched off. Bounds, overflow, narrowing, division/remainder and
shift guards are explicit control flow in the input IR; a pass may delete one
only when it proves the condition cannot occur. Measured in the merged
optimized sieve IR

* the `comp[i]` bounds test was proved redundant from the `i * i < 20e6` loop
  bound and removed;
* the `comp[j] = 1` store keeps `icmp ugt j, 19999999` and its panic branch;
* `j += i` keeps its signed-overflow test;
* `i * i` is emitted as `llvm.smul.with.overflow.i64` with its overflow branch.

The matmul inner loop keeps its index/overflow checks as well. The new panic
tests in §5 exercise the guards after O2; all pass on the optimized native
build and the interpreter.

### Measured artifacts

| item | baseline `691819c` | optimized merged head | change |
|---|---:|---:|---:|
| compiler `vela.exe` | 5,732,864 B | 4,017,664 B | -29.9% |
| standalone `vela-lexer.exe` | 334,336 B | 285,696 B | -14.5% |
| fixpoint IR (`build\fixpoint-bootstrap.ll`) | 57,739,478 B | 26,338,207 B | -54.4% |
| `benchmarks\sieve.vel` IR | 122,450 B | 26,836 B | -78.1% |
| `benchmarks\matmul_serial.vel` IR | 189,399 B | 20,047 B | -89.4% |

Baseline was rebuilt in the detached worktree at 18:14:37–18:18:55 (its earlier
worktree build used the same source and produced 57,739,474 B, a 4-byte path
difference); the optimized merged build ran 20:31:19–20:34:02. Both report
`RESULT: ok`; see the raw build reports and `2026-12-25-metadata.txt`.

## 2. Protocol

* **Machine**: AMD Ryzen 9 5900HX with Radeon Graphics; 16 logical processors;
  31.4 GiB RAM total (`GlobalMemoryStatusEx` probe), 20.1 GB available at the
  start of the final benchmark; Windows NT 10.0.26200.0, registry
  `Windows 10 Home 25H2 build 26200.9711` (reported as the registry spells it).
* **C++ twin**: MSVC 19.44.35213 x64, `/nologo /std:c++20 /O2 /EHsc`
  (`/DRESTRICT` for the restrict variant), built by the harness with the same
  `matmul.cpp` and `sieve.cpp` sources. The C++ code is unchecked: raw arrays /
  `std::vector::operator[]` and plain signed arithmetic. Vela is checked. This
  is **not** a same-check-semantics comparison; no checked C++ twin is included.
* **Vela**: LLVM 23.1.1 (`clang+llvm-23.1.1-x86_64-pc-windows-msvc`), lld
  23.1.1 (`6dfe1677ab8dffbc6ec13d53a1e0215d75147689`), target machine host
  triple with CPU `generic`, features `""`; baseline compiler
  `sha256 4160e052...` (5,732,864 B), optimized compiler
  `sha256 4a003a7b...` (4,017,664 B). The optimized binary is the merged head's
  compiler after the bootstrap rebuild.
* **Benchmark command** (from the repo root):

  ```powershell
  $env:VELA_SELF_BASE = 'C:\Users\Administrator\Downloads\vela-perf-baseline\build\vela.exe'
  powershell -ExecutionPolicy Bypass -File benchmarks\run.ps1 -Reps 21
  ```

  `run.ps1` prints host, OS, memory, git revision, both compiler hashes, LLVM
  and the command; it is part of `2026-12-25-interleaved-reps21.txt`. The git
  line there is `c373a469...` with a clean worktree.
* **Harness** (`benchmarks/run_bench.vel`): each repetition runs **every**
  variant once, alternating forward and reverse order, so background load is
  shared by all variants within a round instead of lining up with one language.
  Each sample validates the printed checksum / prime count. Raw samples are
  printed in round order beside best/median/worst (median = `sorted[reps // 2]`;
  21 is odd); `VELA_SELF_BASE` optionally builds the same two Vela sources with
  a baseline compiler and interleaves those binaries too.
* **Load caveat**: this is a shared team machine; other worktrees compiled and
  ran tests during the day. The final merged run (20:46:56, 20.1 GB free) was
  quieter than the earlier pre-merge run (18:37, 9.9 GB free), where the same
  baseline Vela variant had a median of 1.461 s instead of 0.898 s. That is why
  paired per-round ratios are reported next to raw medians; first-10-round
  medians are also shown for a lower-load subset.

## 3. Results (21 interleaved rounds, seconds, measured inside each program)

Merged optimized head `c373a46`; numbers from
[`2026-12-25-interleaved-reps21.txt`](../benchmarks/results/2026-12-25-interleaved-reps21.txt).

| benchmark / variant | best | median | worst | q1 | q3 |
|---|---:|---:|---:|---:|---:|
| matmul 512×512 f64 — C++ serial | 0.349166 | 0.370673 | 0.436693 | 0.359880 | 0.380307 |
| matmul — C++ restrict | 0.340971 | 0.377179 | 0.416162 | 0.364844 | 0.388626 |
| matmul — Vela baseline (`691819c`) | 0.814973 | 0.897868 | 1.133029 | 0.841789 | 0.943836 |
| matmul — Vela current | 0.390293 | 0.416414 | 0.581030 | 0.409687 | 0.454751 |
| sieve n=20e6 — C++ unchecked ints | 0.090565 | 0.125356 | 0.150969 | 0.119359 | 0.142633 |
| sieve — Vela baseline (`691819c`) | 0.148877 | 0.170704 | 0.230066 | 0.165568 | 0.193074 |
| sieve — Vela current | 0.105131 | 0.127608 | 0.167346 | 0.121583 | 0.133609 |

Paired per-round ratios (each round compares one sample of each variant from
the same round; >1 for a "ratio" row means Vela/current is slower, >1 for a
"speedup" row means current is faster):

| pair | median | IQR | min..max |
|---|---:|---:|---:|
| matmul current / baseline speedup | 2.078× | 2.004–2.205× | 1.683–2.721× |
| matmul current / C++ serial | 1.149× | 1.079–1.228× | 0.953–1.549× |
| matmul baseline / C++ serial | 2.411× | 2.271–2.494× | 2.078–3.141× |
| matmul C++ restrict / C++ serial | 1.009× | 0.978–1.037× | 0.898–1.145× |
| sieve current / baseline speedup | 1.367× | 1.278–1.560× | 1.018–1.975× |
| sieve current / C++ unchecked | 0.956× | 0.868–1.135× | 0.785–1.495× |
| sieve baseline / C++ unchecked | 1.373× | 1.295–1.552× | 1.135–1.876× |

First 10 rounds only (lower load; medians): matmul C++ serial 0.367122,
restrict 0.378174, Vela baseline 0.864972, Vela current 0.420723; sieve C++
unchecked 0.130091, Vela baseline 0.167924, Vela current 0.127593. The
conclusion is unchanged.

Honest reading:

* The optimization is a real win on Vela itself: paired median **2.08×** faster
  on matmul and **1.37×** faster on sieve, with the baseline compiler built at
  `691819c` interleaved in the same rounds.
* On matmul, current Vela is still **~15% slower** than plain MSVC `/O2` C++
  (paired median ratio 1.149, IQR 1.079–1.228; best Vela round was 4.7% ahead,
  worst 55% behind). No "faster than C++" claim.
* On sieve, current checked Vela is at parity with unchecked C++ (paired median
  ratio 0.956, IQR 0.868–1.135 crossing 1; first-10-round medians 0.127593 vs
  0.130091). This is not a demonstrated superiority claim either; the IQR spans
  both sides and the C++ side is unchecked while Vela retains runtime bounds
  and overflow checks. Baseline Vela was 1.37× slower than C++ on this workload.
* `restrict` in the C++ baseline gave no significant benefit in the final run
  (1.009×); one earlier baseline run showed ~7% in its favour. Do not use it as
  evidence for a Vela alias/provenance claim.
* Earlier baseline-only harness run (`-Reps 7`, old grouped-order harness, run
  at `691819c` before any edits; raw
  `2026-12-25-baseline-harness-reps7.txt`): matmul C++ serial median 0.460683,
  C++ restrict 0.428762, Vela serial 1.427899; sieve C++ unchecked 0.184066,
  Vela checked 0.272336. Different day/load and harness version; it is kept as
  the original pre-optimization observation, not the controlled before/after.

### Compile time and build cost

Raw: [`2026-12-25-compile-times.txt`](../benchmarks/results/2026-12-25-compile-times.txt),
[`2026-12-25-metadata.txt`](../benchmarks/results/2026-12-25-metadata.txt).
These are single-run observations under shared load; small differences are noise.

| measurement | baseline | optimized |
|---|---:|---:|
| `vela build benchmarks\sieve.vel` (5 reps, median ms) | 3051 | 2983 |
| `vela build benchmarks\matmul_serial.vel` (5 reps, median ms) | 3034 | 3013 |
| `vela build benchmarks\run_bench.vel` (3 reps, median ms) | 2895 | 3168 |
| self-compile `link-compiler.exe` → `compiler.exe` (one run) | 55 s | 46 s |
| fixpoint emission, bootstrap IR / stage2 IR (one run each) | 6 s / 9 s | 20 s / 19 s |
| full `tools\build.ps1` wall (dominated by PowerShell byte compare) | 258 s | 163 s |

* Small benchmark builds show no clear regression (within about 10% noise;
  the three-rep harness build is 9% slower, the five-rep benchmark builds are
  0.7–2.2% faster).
* Emitting the whole compiler module through O2 is slower per generation
  (6–9 s → 19–20 s), while the IR is 54% smaller and downstream object code and
  byte comparison shrink by more. The 258 s → 163 s full-build wall time is
  mostly `tools/build.ps1`'s PowerShell byte-by-byte IR comparison, so it is
  **not** a compile-speed claim for the compiler.
* Compile-time benchmarks are not part of the 21-rep runtime harness.

## 4. What the optimization did not fix

No LTO/PGO/CPU-feature tuning (`generic` target, default x64 features), no
vectorization of the matmul inner loop (no `restrict` equivalent in Vela), no
automatic bounds-check elimination pass beyond what LLVM proves, no checked
C++-equivalent baseline. These are the main reasons matmul remains behind C++
and sieve is only at parity.

## 5. Memory-safety conformance and unsupported guarantees

### Enforced and tested in this tree

* **Array/string bounds**: runtime checks on read and write; constant
  out-of-range indices are refused at compile time. New panic tests:
  `bounds_negative_index_read`, `bounds_negative_index_write`,
  `bounds_index_at_length` cover a dynamic negative index and the first index
  past the end. Compiled messages are e.g. `index -1 out of range for array of
  length 4 (the compiler could not prove this index in range)`. Existing
  `array_index_out_of_range`, write/struct variants, `str_index_out_of_range`
  and constant-index refusals still pass.
* **Integer overflow / division guards**: checked `+ - *`, unary `-`,
  `//`, `%`, `**`, `abs` and shifts. New panic tests:
  `overflow_sub_runtime` (`INT64_MIN - 1`), `overflow_negate_runtime`,
  `overflow_division_min` (`INT64_MIN // -1`), `remainder_by_zero_runtime`,
  `shift_negative_runtime`, `shift_64_runtime`, `abs_min_runtime`. Existing
  add/mul overflow, divide-by-zero and pow tests still pass.
* **Narrow stores**: runtime range checks for `u8`/`i32` slots:
  `narrow_u8_runtime` (`300 does not fit in u8`), `narrow_i32_runtime`
  (`3000000000 does not fit in i32`).
* **Boundary-valid stress**: `safety_checked_boundaries` (mode `run`, compiled
  and interpreted produce identical output) exercises indices 0/len-1, dynamic
  arithmetic landing exactly on `INT64_MAX`/`INT64_MIN`, the widest valid signed
  products, shifts at count 63, and loops with arrays.
* **Buffer stress**: `safety_buffer_stress` (mode `native`) performs 4096
  pushes across capacity doublings, probes both ends and invalid neighbours
  (`byte_at(len)`/`byte_at(-1)` return -1), invalid `set_byte`/`push`/`truncate`,
  `append_text`, `finish`, and double `release`; all pass compiled.
* **Pattern guards** remain covered by existing `pattern_guard_or` etc.; the
  new guard-focused stress is the bounds/overflow set above.

Test evidence: full suite after the merge — **340 passed, 0 failed** (340
checks, 649 captures), including `selfhost_fixpoint` ("generation 2 reproduces
the LLVM IR byte for byte") and all 14 new safety cases. Raw:
[`2026-12-25-tests-full.txt`](../benchmarks/results/2026-12-25-tests-full.txt).
The merged compiler source changed the lexer/parser digest of `build\compiler.vel`,
so `tests\run.ps1 -UpdateDigests` was run; only `lex vm` and `parse vm` changed
(`842382479 → 476488273`, `156799760 → 809410915`). The fixpoint IR is
26,338,207 bytes identical between bootstrap and stage 2.

### Not supported / not claimed

* **No ownership, move, borrow or lifetime checking in this tree.** The
  ownership work is not merged into `691819c`/`573d6d3`; `docs/TYPE_SYSTEM_AUDIT.zh-CN.md`
  records it as required work. Consequently there is no use-after-move
  rejection to test: copying a struct copies its fields, including raw
  addresses. `bytes.Buffer` copies alias the same heap block; `finish`/`release`
  on one copy leaves a stale pointer in the other, and releasing both can
  double-free. The single-binding double-release test (returns False) does not
  change that; do not describe `Buffer` as a safe owned container yet.
* **Raw `mem` is an unsafe boundary.** `mem.load_i64/store_i64/load_u8/store_u8/copy/fill`
  check null/zero-size only (see `examples/mem.vel` for the defined null case);
  bounds, allocation size and liveness are not tracked. Out-of-range or
  use-after-free access is undefined behaviour and not detected. `addr(a, i)`
  is explicitly an unchecked low-level address primitive.
* **Arena arrays** live until their frame/arena is torn down; there is no
  per-array free. Exhaustion panics; leak/lifetime claims are not made.
* **No `Send`/`Sync` or thread-safety check.** Handles are copyable `int`s, the
  channel carries one 64-bit word, and freeing a mutex/channel while another
  thread can still touch it is a caller error (see
  `docs/CONCURRENCY_MODEL.zh-CN.md`).
* **`extern c` is available in ordinary modules** on this baseline: there is no
  `unsafe` marker, capability model or ABI type check. (Follow-up, task-13 in
  `team/ffi`: declarations are `unsafe extern c def`, calls need an
  `unsafe def` / `unsafe { ... }` context, and extern/unsafe functions are not
  values -- see `docs/FFI_BOUNDARY.zh-CN.md`. It is a static syntax boundary,
  not a capability-value system, and ABI checking is still scalar/`str` only.)
  FFI memory safety is still not claimed.
* **Diagnostic parity caveat (pre-existing, not introduced by O2):** the
  interpreter is itself a checked Vela program. For `INT64_MIN` subtraction
  (and the equivalent addition/multiplication/`abs` paths) its own arithmetic
  can panic at `build/compiler.vel:<line>` instead of the user's source line.
  It still exits non-zero, which is what the `panic` test mode requires; the
  golden records the compiled diagnostic. Unary `-INT64_MIN` on the compiled
  path says `integer overflow (subtraction)` whereas the interpreter says
  `(negation)` — a wording difference already documented at `ll_unary`;
  both refuse with exit status 2.
* **No formal verification, sanitizer, CFI, canary or memory-tagging claim.**
  Optimization can only remove a check LLVM proves redundant; this is tested,
  not proved.
* **Not benchmarked**: concurrency/throughput/latency, peak resident memory,
  compile-time cold/warm against rustc, multi-threaded workloads. Runtime
  timing is wall-clock `now()` (`timespec_get`) inside each program; process
  startup is excluded. C++ is unchecked; Vela is checked; no same-safety C++
  baseline is included.

## 6. Reproduce

```powershell
# baseline compiler, in a detached worktree at 691819c
git worktree add --detach ..\vela-perf-baseline 691819c
cd ..\vela-perf-baseline
$env:VELA_LLVM='C:\Users\Administrator\Downloads\llvm\clang+llvm-23.1.1-x86_64-pc-windows-msvc'
$env:VELA_LLD="$env:VELA_LLVM\bin\lld-link.exe"
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Quiet -Report build\baseline-report.txt

# optimized tree (after merging main and regenerating the seed from merged source)
cd ..\vela-team-perf
.\build\link-compiler.exe
cmd /c "C:\Users\Administrator\Downloads\vela\build\old-emitter.exe emit-c build\compiler.vel > compiler\bootstrap\vela.c"
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Quiet -Report build\merged-build-report.txt

# digests + full suite (UpdateDigests also runs the normal suite afterwards)
powershell -ExecutionPolicy Bypass -File tests\run.ps1 -UpdateDigests -Quiet
powershell -ExecutionPolicy Bypass -File tests\run.ps1 -Quiet

# benchmark with baseline control interleaved in the same rounds
$env:VELA_SELF_BASE = '..\vela-perf-baseline\build\vela.exe'
powershell -ExecutionPolicy Bypass -File benchmarks\run.ps1 -Reps 21
```

Raw files:

* [`2026-12-25-interleaved-reps21.txt`](../benchmarks/results/2026-12-25-interleaved-reps21.txt)
  — final merged-head metadata, raw samples, best/median/worst, answer per variant.
* [`2026-12-25-baseline-harness-reps7.txt`](../benchmarks/results/2026-12-25-baseline-harness-reps7.txt)
  — original pre-optimization harness run at `691819c`.
* [`2026-12-25-metadata.txt`](../benchmarks/results/2026-12-25-metadata.txt)
  — hashes, sizes, build/step timestamps, digest note.
* [`2026-12-25-compile-times.txt`](../benchmarks/results/2026-12-25-compile-times.txt)
  — per-invocation compile-time raw ms.
* [`2026-12-25-tests-full.txt`](../benchmarks/results/2026-12-25-tests-full.txt)
  — full 340-check suite log (includes fixpoint).
* [`2026-12-25-build-baseline.txt`](../benchmarks/results/2026-12-25-build-baseline.txt),
  [`2026-12-25-build-baseline-initial.txt`](../benchmarks/results/2026-12-25-build-baseline-initial.txt),
  [`2026-12-25-build-optimized.txt`](../benchmarks/results/2026-12-25-build-optimized.txt)
  — build reports.
