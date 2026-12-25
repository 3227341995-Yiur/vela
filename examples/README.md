# Vela examples

Short, runnable programs that show today's Vela the way a newcomer should meet
it: real modules, real types, real text and IO, real async and real OS threads.
Nothing here narrates compiler history; every file is a program you can run.

Every example is part of the conformance suite: its row is in
[`tests/manifest.txt`](../tests/manifest.txt), and the exact stdout checked on the
compiled and interpreted paths is in `tests/golden/<case>.out`. The outputs
quoted below are those tested outputs.

Run commands from the repository root after building the compiler
(`powershell -ExecutionPolicy Bypass -File tools\build.ps1`).

```powershell
# Interpreted run (the `run` rows also compile and run natively in the suite).
.\build\vela.exe run examples\generics.vel

# Compile to a native executable and run it.
.\build\vela.exe build examples\generics.vel
.\examples\generics.exe
```

A few practical notes:

- **Native-only examples** (`thread.vel`, `fs.vel`, `builder.vel`, `mem.vel`)
  use OS threads, host filesystem calls or raw heap storage. Compile them with
  `build`; the interpreter cannot execute those calls.
- **Scratch files.** `io.vel` and `fs.vel` write under `tests/.work`, which
  `tests/run.ps1` creates. For a manual first run in a fresh checkout, create it
  once with `New-Item -ItemType Directory -Force tests\.work`. Their output is
  deterministic because they overwrite, clean up, or filter their own names.
- **Run the suite** with `powershell -ExecutionPolicy Bypass -File tests\run.ps1`
  (add `-Fast` to skip the compiler self-build fixpoint while iterating).

## Index

| Example | What it teaches | Key output |
|---|---|---|
| [`ledger/main.vel`](ledger/main.vel) with [`money.vel`](ledger/money.vel) and [`menu.vel`](ledger/menu.vel) | A real three-file program: `import` aliases and `from ... import`; only `pub` names cross a module boundary; public enum variants through a module alias (`menu.Coffee`); structs, `Display`/`Ordered` impls and generic `std.collections`/`std.fmt` helpers on a local type; for-in over an array; a closure captured by value and a higher-order function parameter; `Option`/`Result` with `?`. | `total (10% off)          $21.47`, `Matcha is not on the menu` |
| [`generics.vel`](generics.vel) | Type parameters on functions and a constrained generic struct (`Vault[T: Ordered]`); multiple trait bounds (`T: Ordered + Display`); a user trait (`Ranked`) plus library traits; `std.collections` `Box[T]` and `max_of`; generic code over `Array[T, 4]`; closures capturing a scalar by value. | `best of four: Sun Sigil (71)`, `forged Ember Glass: 107` |
| [`str.vel`](str.vel) | Strict Unicode text with `std.text`: scalar counts, checked slicing, `text.split`/`text.lines`, the `text.chars` scalar iterator and `?` with `TextError`. Byte/text toolkit from `std.str`: trim, replace, case, comparison-driven sorting, search helpers, parsing. Malformed UTF-8 is refused with a typed error. | `scalars 116, bytes 117`, `malformed refused: invalid UTF-8 lead byte at byte 0` |
| [`formatting.vel`](formatting.vel) | `f"..."` interpolation of arbitrary expressions; `std.fmt` `Display` (including a user `impl Display`); width, fill and left/right/center alignment counted in Unicode scalars; `format_fixed`; `?` and `FormatError` for an invalid fill; `fmt.show`. | `left    [café....]`, `bad     [error: fill must be exactly one valid UTF-8 scalar: [ab]]` |
| [`encoding.vel`](encoding.vel) | Hex, base64 and percent encoding round-trips; the module-qualified type name `encoding.DecodeResult`; one shared `DecodeResult` enum handled by a single pattern-matching helper; UTF-8 validation says `True False` for good and malformed bytes. | `base64    VmVsYSAmIGZyaWVuZHM=`, `url back  ok [café au lait]` |
| [`io.vel`](io.vel) | File and stream IO with `std.io`: `try_write_file` + `?` with typed `IoError`, `append_file`, `read_file`, `count_lines` and the lazy `io.lines` iterator; `copy[StrReader, CountingWriter]` through the `Reader`/`Writer` traits; `write_joined` over a lazy `str.Split`; lexical `std.path` helpers; a directory write refused as data. | `entry one: 33 bytes`, `streamed through copy: 57 bytes`, `labels written: True, content [alpha \| beta \| gamma]` |
| [`async_pipeline.vel`](async_pipeline.vel) | `async def` / `await` for sequential async calls; `Future[T]`; `map`, `then`, `flat_map` and `recover` with lambdas, a helper-returned closure and `Error` callbacks; `fail` / `error_message`; `block_on` as the explicit synchronous boundary. A captured label proves by-value capture for callbacks. | `quote for 2: 3348 cents`, `quote for 0: declined: units must be positive`, `callback: standard: 1850 cents` |
| [`thread.vel`](thread.vel) *(native)* | Real OS threads and a bounded `std.sync` channel used as both job queue and result queue; a thread entry is a named `(int) -> None` function carrying one int (the channel handle); `join` every worker before closing and freeing the channel; a first taste of `std.iter.span` for enqueuing. | `queued 6, workers joined 3`, `results 6, sum 91` |
| [`fs.vel`](fs.vel) *(native)* | `std.fs` housekeeping under `tests/.work`: `listing` + `str.lines` filtered to our own `fs_demo_*` names so unrelated files cannot affect the output; `names_of` into a caller array on the fixed `library/std/src/fs` directory (at most 64 slots); `contains`, `rename`, `remove`, reading a moved file. The listing helper goes through the host shell on this Windows target. | `demo entries: 2 -> fs_demo_a.txt fs_demo_b.txt`, `fs module entries: 1 -> mod.vel`, `rename a -> moved: True` |
| [`builder.vel`](builder.vel) *(native)* | The owned growable byte builder `std.bytes.Buffer`: `append_text`, `push`, `text`, `length`, `capacity`, `is_empty` and the consuming `finish`; pass it as one `mut` binding (copying aliases the block, and there is no destructor yet). Native-only because it allocates raw heap storage. | `append ok True; bytes 32; room reserved True`, `finish: 32 bytes, last row [oat latte,7], empty after True` |
| [`mem.vel`](mem.vel) *(native, low-level)* | **Unchecked memory behind safe wrappers:** `std.mem` blocks with `store_i64`/`load_i64`, `store_byte`/`load_byte`, `copy`, `fill`, `release`, and zero/negative sizes refused. The public functions are safe to call, but their bodies are inside the standard library's unsafe boundary and the operations check none of your addresses, bounds or ownership rules; keep `std.mem` for runtime/FFI internals, not application data. | `store word: True, load word: -7`, `copy: True, copied word: -7` |
| [`math.vel`](math.vel) | A tiled-wall planner built from `std.math`: `gcd`/`lcm` for ratio and border, `clamp`, `min`, `max`, `abs`, `sign`, `pow_int`, `percent`, `is_even`/`is_odd`, plus a conditional expression. | `wall 180 x 72 cm -> aspect 5:2`, `border pattern repeats every 24 cm; widest common unit 4 cm` |
| [`time.vel`](time.vel) | Timezone-free instants with `std.time`: `format_utc` / `parse_utc` through an exhaustive `UtcResult` match, `Result` + `?` around parsing, `hms` / `mss` durations, leap years, month lengths, civil-day and weekday arithmetic, and elapsed-time orderings printed without exposing the moving clock value. | `window 2026-03-01T08:00:00Z -> 2026-03-01T09:30:15Z: 1:30:15 (90:15)`, `bad date refused: day is out of range for this month` |
| [`test.vel`](test.vel) | A self-testing program with `std.test`: a caller-owned `Tally`, `check_int`/`check_str`/`check_true`/`check_false`, `report` returning the failure count, and two deliberate failures so the diagnostic format is visible. | `FAIL deliberate mismatch: got 3, want 4`, `6 passed, 2 failed`, `failures: 2` |

## Themes covered

- **Modules and visibility:** multi-file `ledger` (aliases, `from`, `pub`,
  private helpers, chained module imports), `menu.Coffee` enum variants.
- **Types and semantics:** typed functions, structs and enums, methods and
  trait impls, exhaustive pattern matching, `Option`/`Result` and `?`.
- **Generics and traits:** generic functions/structs, constraint bounds on
  types and functions, user and standard-library traits, monomorphised
  `std.collections` and `std.fmt` over local types.
- **Ownership and arrays:** non-Copy arrays passed by borrow and reused,
  arrays mutated through `mut` bindings, struct values copied, closures
  capturing scalars by value, and `TextError`/`IoError`/`FormatError` values
  propagated with `?`.
- **Iteration:** `for ... in` over arrays, `str.Split` / `str.Lines` /
  `text.CharSeq` library iterators, `io.lines`, and `std.iter.span`.
- **Functions as values:** lambdas, closures returned from helpers, closures
  captured by value, higher-order `checkout(..., pricing)`, and async callbacks.
- **Standard library surface:** `std.str`, `std.text`, `std.fmt`, `std.encoding`,
  `std.io` typed streams, `std.path`, `std.math`, `std.time`, `std.test`,
  `std.bytes.Buffer`, `std.fs`, `std.mem`, `std.thread`, `std.sync`,
  `std.collections`, `std.iter`.
- **Async:** `async def`, `await`, `Future[T]`, `map`/`then`/`flat_map`/`recover`,
  `fail` / `Error`, and `block_on`.
- **Native concurrency and low-level boundaries:** OS threads plus a bounded
  channel with explicit join-before-free, and clearly marked native-only raw
  memory examples (`builder.vel`, `mem.vel`).

## Honest limits

The examples stick to features that are implemented and covered by the
conformance suite. They do **not** pretend that later slices already exist:

- generic `enum`s, generic methods and `async` methods/lambdas are not part of
  today's language;
- async execution is a single-thread FIFO job queue, not M:N parallelism;
  cooperative `cancel` and structured `TaskGroup` are implemented (covered by
  `tests/cases/core/async_cancel.vel` and `tests/cases/core/async_group.vel`);
  this tour's async example stays with `await` and the combinator callbacks;
- thread, channel, mutex and `mem` handles are plain integers with **no**
  static `Send`/`Sync`, ownership or lifetime checking, so the caller joins and
  frees in the right order;
- `std.mem` and `std.bytes.Buffer` are native-only raw-store tools and the
  interpreter cannot execute them.  Today's `extern c` declarations and
  `unsafe def` functions may be called only inside an explicit `unsafe` block
  (or an `unsafe def` body); these examples call the standard library's safe
  wrappers and do not declare their own externs — see
  [`docs/FFI_BOUNDARY.zh-CN.md`](../docs/FFI_BOUNDARY.zh-CN.md);
- networking, UTF-16/32 transcoding, BOM handling and exhaustive error-path
  probes live in `tests/cases/` rather than in these short examples.
