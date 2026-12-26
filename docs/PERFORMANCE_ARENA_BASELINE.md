# Vela arena backing: BSS-backed default arena (2026-12-26)

Follow-up to [`PERFORMANCE_SAFETY_BASELINE.md`](PERFORMANCE_SAFETY_BASELINE.md).
That report measured the O2 pipeline (`c373a46`) and left matmul about 15%
behind the C++ twin and sieve at parity.  This report records one further,
smaller change: on Windows the default arena is backed by the image's own BSS
instead of a fresh `VirtualAlloc(MEM_RESERVE)` region.

**Code commit measured:** `b4fccaba89d01df009e38e4dd4e260731925a8fb`
(branch `team/perf-clean`, parent `ccd86b8` = verified main, 453/453).  The
benchmark ran on a clean tree at that commit; only docs and raw results were
added afterwards.  Raw output is in `benchmarks/results/2026-12-26-bss-arena-*`.

## 1. What changed

[`runtime/vela_runtime.h`](../runtime/vela_runtime.h), only:

* under `VELA_LAZY_REGIONS` (defined on `_WIN32`) a static
  `uint8_t vela_bss_arena[256 << 20]` is added to the runtime object.  The
  object's `.bss` grows from 0x78 to 0x10000078 bytes; the linked image maps the
  array as demand-zero pages in its own (merged) `.data` section.
* `vela_arena_init`: when the requested cap fits the array (`cap <= sizeof
  vela_bss_arena`, i.e. the default 256 MB or `VELA_ARENA_MB <= 256`) the arena
  base is that array, and `committed` is set to `cap` so `vela_arena_commit`
  has no work to do.  A larger cap (`VELA_ARENA_MB > 256`) takes the unchanged
  `VirtualAlloc(MEM_RESERVE)` + 1 MB-step commit path.  Non-Windows still uses
  `malloc(cap)`.
* Nothing else: the 16-byte bump alignment, zeroed storage, the exhaustion
  panic, `VELA_ARENA_MB` and every bounds/overflow check are untouched.  The
  arena's callers and its pointer arithmetic are unchanged.

Not ported from the earlier perf WIP commit `4ac3bf9`: the
`llvm.smul.with.overflow` multiply lowering, `LLVMPassBuilderOptionsSetLoopUnrolling(0)`,
and its four new multiply-overflow panic tests.  Those change the compiler /
IR; the WIP run reported that backend experiment at 0.971 s matmul against a
0.688 s baseline (C++ 0.557 s), so this branch leaves it out and changes only
the C runtime object.

No compiler source changed.  The native bootstrap seed was regenerated with
`tools/build.ps1 -RegenerateSeed` (the seed links the runtime object), and a
second build from the regenerated seed reproduces the fixpoint.

### A/B isolation

`emit-llvm` for both benchmark sources is **byte-identical** between the
baseline compiler and this compiler:

| source | sha256 of emitted LLVM IR | bytes |
|---|---|---:|
| `benchmarks/matmul_serial.vel` | `e9e394d31b4931468537aa1543da918884f66040ab3aa89c61249c94a4bf6e1a` | 43,642 |
| `benchmarks/sieve.vel` | `354fbaac29e0de399123eafd90d1bad47446bc1d9c71423f4939962e5277a6e9` | 57,304 |

So baseline and current binaries differ only in the linked runtime object (and
COFF timestamps).  Confirmed from the images: a Vela benchmark binary built by
the baseline is 180,224 bytes of `SizeOfImage`, the patched one 268,615,680
(+256 MB virtual); both are 156,672 bytes on disk.  The C++ matmul twin
(`static double A/B/C[NN]`, i.e. also BSS) is 6,455,296 bytes of image.

## 2. Protocol

* **Machine**: AMD Ryzen 9 5900HX with Radeon Graphics, 16 logical processors,
  Windows 10 Home 25H2 build 26200.9711 (same host as the 2026-12-25 report).
  *Shared team machine*: other worktrees' builds and test suites were running
  during both runs (`Get-Process` showed `run_tests`/`vela` from other trees;
  `Get-Counter` CPU 42-58% just before the runs; 18.5-19.1 GB available).
  No CPU pinning; no attempt to silence the machine.  Paired within-round
  ratios, not two medians taken hours apart, are the primary evidence.
* **Baseline**: the clean tree at `ccd86b8` was built *before* the patch
  (`tools/build.ps1 -Quiet`, 06:03:56-06:09:08, 46,338,812-byte fixpoint).
  Its toolchain was copied to a sibling directory
  `C:\Users\Administrator\Downloads\vela-perf3-baseline\` holding `vela.exe`
  (sha256 `ab25daeb...`, 7,236,096 B), `vela_llvm_runtime.obj` (sha256
  `e6c70510...`), `vela_llvm_shim.obj` and `LLVM-C.dll`.  The driver searches
  for `vela_llvm_runtime.obj` beside its own executable first, so the baseline
  compiler links baseline-runtime objects and the current one links patched
  ones; `VELA_SELF_BASE` only points at the baseline `vela.exe`.
* **Patched**: `build\vela.exe` sha256 `b0a0869d...` (7,236,096 B; this hash
  is in the benchmark metadata lines), `build\vela_llvm_runtime.obj` sha256
  `1dc83312...` (recorded before the runs).  (Build artifacts are not
  bit-reproducible:
  COFF timestamps change their hashes between rebuilds.  The seed gz is
  stable: sha256 `51db0c05...`, 2,387,656 bytes.)
* **Toolchain**: LLVM/lld 23.1.1 (`6dfe1677...`); MSVC 19.44.35213 x64
  `/nologo /std:c++20 /O2 /EHsc` for the C++ twin (unchecked: raw arrays /
  `std::vector::operator[]`), `cl /nologo /std:c11 /O2 /utf-8` for the runtime
  object; Vela keeps its bounds and overflow checks.
* **Harness**: `benchmarks/run.ps1 -Reps 21` (06:48:47) and `-Reps 41`
  (06:51:42) with `VELA_SELF_BASE` set, so each round runs C++ serial, C++
  restrict, Vela baseline, Vela current (matmul) and C++ unchecked, Vela
  baseline, Vela current (sieve), alternating forward/reverse order.  Every
  sample validates its answer (matmul checksum 1090512707, sieve primes
  1270607).  Times are `now()` inside the program; arena allocation and the
  array initialisation loops are outside the timed region (the optimized IR
  called `vela_llvm_arena_alloc` and `vela_llvm_now` in that order at
  measurement time; the arena is now the LLVM-generated `vl$arena_alloc` with
  `vl$runtime_init` and private `vela.arena.bss`/`vela.arena.state` globals, and
  the clock is `vl$now` — same BSS-backed 256 MB default, same semantics).
* **Analysis**: `benchmarks/analyze-results.ps1` (ported from `4ac3bf9`;
  analysis only, not on any build path) reads the raw per-round samples and
  prints best/median/worst plus quantiles by linear interpolation and paired
  per-round ratios.

## 3. Results

### Run 1 - 21 interleaved rounds (`2026-12-26-bss-arena-reps21.txt`)

Seconds, measured inside each program:

| benchmark / variant | best | median | worst | q1 | q3 |
|---|---:|---:|---:|---:|---:|
| matmul 512x512 f64 - C++ serial | 0.392045 | 0.486157 | 0.572513 | 0.456511 | 0.516340 |
| matmul - C++ restrict | 0.410856 | 0.493223 | 0.578530 | 0.441581 | 0.518317 |
| matmul - Vela baseline serial (`ccd86b8` + VirtualAlloc arena) | 0.404453 | 0.497486 | 1.482284 | 0.425038 | 0.715394 |
| matmul - Vela current serial (BSS arena) | 0.276560 | 0.308242 | 0.344762 | 0.299637 | 0.322107 |
| sieve n=20e6 - C++ unchecked ints | 0.098454 | 0.113547 | 0.142930 | 0.109388 | 0.120054 |
| sieve - Vela baseline checked ints | 0.106686 | 0.124147 | 0.143070 | 0.117679 | 0.133038 |
| sieve - Vela current checked ints | 0.115478 | 0.128514 | 0.151827 | 0.121042 | 0.134066 |

Paired per-round ratios (a / b; >1 means a is slower, <1 means a is faster):

| pair | median | IQR | min..max |
|---|---:|---:|---:|
| matmul C++ restrict / C++ serial | 1.0105 | 0.9532..1.0807 | 0.7680..1.1424 |
| matmul Vela baseline / C++ serial | 1.0277 | 0.9082..1.4761 | 0.7980..2.9482 |
| matmul Vela current / C++ serial | 0.6186 | 0.6058..0.6818 | 0.5696..0.8738 |
| matmul Vela current / Vela baseline | 0.6302 | 0.4359..0.7197 | 0.2059..0.7752 |
| sieve Vela baseline / C++ unchecked | 1.0543 | 1.0350..1.1147 | 0.9239..1.3380 |
| sieve Vela current / C++ unchecked | 1.1426 | 1.0291..1.1648 | 0.9058..1.5421 |
| sieve Vela current / Vela baseline | 1.0251 | 0.9748..1.1029 | 0.8367..1.2092 |

### Run 2 - 41 interleaved rounds (`2026-12-26-bss-arena-reps41.txt`)

| benchmark / variant | best | median | worst | q1 | q3 |
|---|---:|---:|---:|---:|---:|
| matmul - C++ serial | 0.379404 | 0.448779 | 0.566267 | 0.423250 | 0.478792 |
| matmul - C++ restrict | 0.382754 | 0.441406 | 0.583842 | 0.420573 | 0.492766 |
| matmul - Vela baseline serial | 0.383688 | 0.502160 | 1.630508 | 0.435080 | 0.597862 |
| matmul - Vela current serial | 0.264080 | 0.304031 | 0.383300 | 0.282164 | 0.321006 |
| sieve - C++ unchecked ints | 0.108283 | 0.125127 | 0.152492 | 0.120909 | 0.132875 |
| sieve - Vela baseline checked ints | 0.118241 | 0.132821 | 0.170592 | 0.126952 | 0.138599 |
| sieve - Vela current checked ints | 0.122553 | 0.140619 | 0.166937 | 0.130480 | 0.146437 |

| pair | median | IQR | min..max |
|---|---:|---:|---:|
| matmul C++ restrict / C++ serial | 1.0126 | 0.9656..1.0324 | 0.8686..1.1194 |
| matmul Vela baseline / C++ serial | 1.1380 | 0.9933..1.3078 | 0.7386..4.2976 |
| matmul Vela current / C++ serial | 0.6696 | 0.6176..0.7269 | 0.5542..0.8684 |
| matmul Vela current / Vela baseline | 0.6169 | 0.5448..0.6624 | 0.1731..0.8159 |
| sieve Vela baseline / C++ unchecked | 1.0542 | 0.9871..1.1140 | 0.8366..1.2611 |
| sieve Vela current / C++ unchecked | 1.1043 | 1.0257..1.1598 | 0.9028..1.3015 |
| sieve Vela current / Vela baseline | 1.0449 | 0.9894..1.1024 | 0.9224..1.2436 |

Pooled over the 62 rounds of both runs (descriptive only; the machine's load
changed between and during runs): matmul C++ serial 0.460089
(q1 0.427034, q3 0.497673), C++ restrict 0.452184, Vela baseline 0.499823
(q1 0.430752, q3 0.622174), Vela current 0.307650 (q1 0.290643, q3 0.321832);
sieve C++ unchecked 0.123064 (q1 0.117642, q3 0.130148), Vela baseline
0.131645 (q1 0.122666, q3 0.137476), Vela current 0.135351 (q1 0.127310,
q3 0.145400).

### Same-binary attribution (experiment only; the toggle is not shipped)

To separate the arena's memory backing from code layout, one temporary runtime
object was built in which `vela_arena_init` took the VirtualAlloc path only when
`VELA_ARENA_LEGACY=1` was set in the environment.  The *same binary* then ran
both ways.  `benchmarks/matmul_serial.vel` and `benchmarks/sieve.vel` were
rebuilt with it, and 21 interleaved rounds ran four variants: `bss_new`
(that binary, default = BSS), `legacy_toggle` (same binary, env=1 =
VirtualAlloc), `baseline_old` (baseline compiler + baseline runtime) and
`current_prev` (a normal build from run 2).  Raw:
`2026-12-26-bss-arena-toggle-raw.txt`, summary:
`2026-12-26-bss-arena-toggle-summary.txt`.

| bench | variant | median | q1 | q3 | min | max |
|---|---|---:|---:|---:|---:|---:|
| matmul | bss_new | 0.306764 | 0.297760 | 0.312537 | 0.287039 | 0.336261 |
| matmul | legacy_toggle | 0.530388 | 0.475666 | 0.883584 | 0.381024 | 1.437058 |
| matmul | baseline_old | 0.522344 | 0.465930 | 0.712003 | 0.418042 | 1.572127 |
| matmul | current_prev | 0.304789 | 0.292732 | 0.320959 | 0.279909 | 0.340018 |
| sieve | bss_new | 0.131540 | 0.128137 | 0.141839 | 0.121756 | 0.182473 |
| sieve | legacy_toggle | 0.132374 | 0.128837 | 0.138696 | 0.119549 | 0.156047 |
| sieve | baseline_old | 0.132018 | 0.128296 | 0.137402 | 0.123888 | 0.151036 |
| sieve | current_prev | 0.133769 | 0.128150 | 0.138040 | 0.120847 | 0.153345 |

Paired per-round ratios:

| bench | pair | median | IQR | min..max |
|---|---|---:|---:|---:|
| matmul | legacy_toggle / bss_new | 1.7381 | 1.5026..3.0463 | 1.1331..4.5579 |
| matmul | baseline_old / bss_new | 1.6907 | 1.5061..2.2788 | 1.3917..4.9663 |
| matmul | current_prev / bss_new | 0.9854 | 0.9740..1.0262 | 0.8866..1.1341 |
| matmul | legacy_toggle / baseline_old | 0.9527 | 0.8216..1.3531 | 0.3026..3.2751 |
| sieve | legacy_toggle / bss_new | 1.0063 | 0.9327..1.0525 | 0.6721..1.1360 |
| sieve | baseline_old / bss_new | 1.0012 | 0.9084..1.0480 | 0.7623..1.1573 |
| sieve | current_prev / bss_new | 0.9912 | 0.9328..1.0250 | 0.7561..1.1750 |
| sieve | legacy_toggle / baseline_old | 1.0166 | 0.9603..1.0452 | 0.8747..1.1820 |

The same binary is 1.74x slower on matmul when its arena comes from
VirtualAlloc (all 21 rounds: min ratio 1.13), and two independently built
BSS-arena binaries agree (current_prev / bss_new 0.985).  So the matmul effect
follows the arena's backing, not compiler code layout.  On sieve the same
toggle gives parity (1.006, IQR 0.933..1.052).

## 4. Honest reading

* **The arena change is a real, reproducible win on matmul.**  Vela
  current / Vela baseline paired median is **0.630** (21 reps, IQR
  0.436..0.720) and **0.617** (41 reps, IQR 0.545..0.662): about **37-38%
  faster**.  Vela current beat the baseline in every one of the 62 rounds.
  The baseline is bimodal under this load (raw matmul samples 0.384..1.630 s,
  q3 0.598..0.715) while the BSS-arena build is tight (0.264..0.383 s, q3
  0.321..0.322), so part of the measured win is variance removal; the
  same-binary toggle shows the same direction with identical code.
* **Versus the C++ twin.**  Vela current was faster than the unchanged
  MSVC `/O2` C++ serial twin on this workload in both runs: paired median
  **0.619** (run 1, IQR 0.606..0.682) and **0.670** (run 2, IQR 0.618..0.727).
  This is a measured paired result on one machine/workload, not a general "Vela
  beats C++" claim: the C++ twin is unchecked (raw `double[NN]` static arrays,
  i.e. also BSS) while Vela keeps its bounds/overflow checks, the machine was
  shared, and C++ restrict ~ C++ serial (1.011 / 1.013) confirmed restrict is
  irrelevant here.  For context, on 2026-12-25 `c373a46` Vela (VirtualAlloc
  arena) measured 1.149x slower than C++ serial, and today's baseline compiler
  measured 1.028x (run 1) / 1.138x (run 2) slower than C++ serial.  The arena
  backing alone flips the comparison on this benchmark on this machine.
* **Sieve: no regression attributable to the change; no improvement claimed.**
  The two harness runs give Vela current / Vela baseline paired medians
  1.025 (IQR 0.975..1.103) and 1.045 (IQR 0.989..1.102) - a ~2.5-4.5% point
  estimate slightly above 1, with the IQR crossing 1.  The same-binary toggle
  (which is the cleaner test of the backing alone) gives 1.006 (IQR
  0.933..1.052) and baseline_old / bss_new 1.001 (0.908..1.048): parity.  So
  treat sieve as unchanged within noise.  If a strict "point estimate must not
  exceed 1" bar is required, this is the caveat: the two harness-run point
  estimates were above 1 while the attribution experiment was not.
* **Mechanism is not established.**  No hardware counters, page-fault counts or
  working-set measurements were taken.  The effect is attributed to the arena
  backing by the same-binary toggle, not explained.  (Both arenas are
  demand-zero and the timed loops touch already-initialised pages.)
* **Load caveat.**  The host is a shared team machine: other worktrees were
  building and running suites during the runs.  Absolute medians are not
  comparable with the 2026-12-25 numbers (different load); paired per-round
  ratios are the evidence.  Two runs of different length (21 and 41 reps)
  agreed.
* **What is not claimed**: startup/load time, resident memory, commit charge,
  multi-threaded or other workloads, other platforms (non-Windows unchanged),
  compile time.  Not benchmarked.

## 5. Cost and safety

* **Virtual footprint**: every Windows executable linked with the runtime gets
  a 256 MB demand-zero region: `SizeOfImage` grows from 180,224 to 268,615,680
  for the Vela benchmark binaries; file size on disk is unchanged (156,672 B),
  because the region is uninitialised data.  Before this change the arenas
  were *reserved* (also 256 MB of address space, but not part of the image).
* **Not measured**: process start / loader time, working-set and commit charge,
  behaviour when many such images are loaded at once.  Only pages a program
  touches should be committed, as for any demand-zero section, but that was not
  measured here.
* **Safety checks kept**: all bounds/overflow checks are in emitted IR and
  untouched.  A probe program (`Array[int, 300000]`, 2.4 MB) verifies:
  default -> prints 7, exit 0; `VELA_ARENA_MB=257` (VirtualAlloc fallback) ->
  prints 7, exit 0; `VELA_ARENA_MB=1` -> `vela: panic: arena exhausted (asked
  for 2400000 bytes, 0 of 1048576 used); raise it with VELA_ARENA_MB`, exit 2.
  Raw: `benchmarks/results/2026-12-26-bss-arena-probe.txt`.
* `VELA_ARENA_MB` between 1 and 256 uses the BSS array with that cap (no
  over-allocation beyond the requested cap); above 256 uses the reservation
  path.  `VELA_ARENA_MB=0`/unset keeps its previous meaning (256 MB default).
  Non-Windows (`malloc`) is unchanged.
* The 256 MB constant is `VELA_BSS_ARENA_BYTES`; only a program whose runtime
  object is linked with this header sees the larger image.

## 6. Verification run

All on commit `b4fccaba89d01df009e38e4dd4e260731925a8fb` (implementation);
build reports are in `benchmarks/results/2026-12-26-bss-arena-build-*.txt`.

| step | result |
|---|---|
| baseline build of clean `ccd86b8` (06:03:56-06:09:08) | `RESULT: ok`, fixpoint 46,338,812 bytes identical |
| `tools\build.ps1 -Quiet -RegenerateSeed` (06:09:33-06:14:51) | `RESULT: ok`, fixpoint 46,338,812 bytes identical, seed regenerated (2,387,656 bytes) |
| second `tools\build.ps1 -Quiet` from the regenerated seed (06:15:05-06:20:26) | `RESULT: ok`, fixpoint 46,338,812 bytes identical |
| `tests\run.ps1 -UpdateDigests -Quiet` | 62 digests recorded; `tests/golden/digests.txt` unchanged (no diff) |
| `tests\run.ps1 -Quiet` (full suite) | **453 passed, 0 failed (of 453 checks, 853 captures)**; includes `ok selfhost_fixpoint (generation 2 reproduces the LLVM IR byte for byte)` |
| arena probe (default / 257 / 1 MB) | exit 0 / exit 0 / exit 2 panic message, see above |
| `emit-llvm` baseline vs current, matmul and sieve | identical sha256 (see section 1) |
| `tools\check-repository.ps1` | `check-repository: 1002 tracked files, limit 5 MB, no generated or non-language artifacts`; `RESULT: ok` |

The full-suite log is `benchmarks/results/2026-12-26-bss-arena-tests-full.txt`.
Wall time of the full suite under shared load was about 25 minutes; the build
and fixpoint evidence is in the build reports.  The seed gz hash is
`51db0c0588fd53485dd7c48f870245d6b7aa7d52bfada39fbb7ef85fbd6c229f`.

## 7. Reproduce

```powershell
# baseline: clean main ccd86b8, before editing runtime/vela_runtime.h
$env:VELA_LLVM = 'C:\Users\Administrator\Downloads\llvm\clang+llvm-23.1.1-x86_64-pc-windows-msvc'
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Quiet -Report build\baseline-report.txt
# save the baseline toolchain in its own directory so its runtime object stays paired:
#   copy build\vela.exe, build\vela_llvm_runtime.obj, build\vela_llvm_shim.obj,
#   build\LLVM-C.dll  ->  ..\vela-perf3-baseline\

# patched: with the runtime change
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Quiet -RegenerateSeed
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Quiet          # verify new seed
powershell -ExecutionPolicy Bypass -File tests\run.ps1 -UpdateDigests -Quiet
powershell -ExecutionPolicy Bypass -File tests\run.ps1 -Quiet

# paired benchmark (baseline interleaved in the same rounds)
$env:VELA_SELF_BASE = '..\vela-perf3-baseline\vela.exe'
powershell -ExecutionPolicy Bypass -File benchmarks\run.ps1 -Reps 21 | Tee-Object benchmarks\results\2026-12-26-bss-arena-reps21.txt
powershell -ExecutionPolicy Bypass -File benchmarks\analyze-results.ps1 benchmarks\results\2026-12-26-bss-arena-reps21.txt
```

The same-binary attribution experiment is not part of the shipped code; it was
a temporary edit of `vela_arena_init` (`getenv("VELA_ARENA_LEGACY") == NULL` in
the BSS guard) compiled with the runtime's `cl` command, then reverted
(`git checkout -- runtime/vela_runtime.h` and the runtime object recompiled).

## 8. Raw files

* [`2026-12-26-bss-arena-reps21.txt`](../benchmarks/results/2026-12-26-bss-arena-reps21.txt),
  [`...-reps21-analysis.txt`](../benchmarks/results/2026-12-26-bss-arena-reps21-analysis.txt)
* [`2026-12-26-bss-arena-reps41.txt`](../benchmarks/results/2026-12-26-bss-arena-reps41.txt),
  [`...-reps41-analysis.txt`](../benchmarks/results/2026-12-26-bss-arena-reps41-analysis.txt)
* [`2026-12-26-bss-arena-toggle-summary.txt`](../benchmarks/results/2026-12-26-bss-arena-toggle-summary.txt),
  [`...-toggle-raw.txt`](../benchmarks/results/2026-12-26-bss-arena-toggle-raw.txt)
* [`2026-12-26-bss-arena-probe.txt`](../benchmarks/results/2026-12-26-bss-arena-probe.txt)
* [`2026-12-26-bss-arena-build-baseline.txt`](../benchmarks/results/2026-12-26-bss-arena-build-baseline.txt),
  [`...-build-patched.txt`](../benchmarks/results/2026-12-26-bss-arena-build-patched.txt),
  [`...-build-second.txt`](../benchmarks/results/2026-12-26-bss-arena-build-second.txt)
* [`2026-12-26-bss-arena-tests-full.txt`](../benchmarks/results/2026-12-26-bss-arena-tests-full.txt)
