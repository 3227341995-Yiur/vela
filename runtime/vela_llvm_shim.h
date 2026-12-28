/* runtime/vela_llvm_shim.h - the scalar C surface over `llvm-c`.
 *
 * Phase 2 of the LLVM plan is: `vm.exe` carries its own code generator, the way
 * `rustc` carries LLVM, and writes a COFF object itself instead of handing C text
 * to `cl.exe`.  `compiler/LLVM_PLAN.md` records why a shim has to exist at all:
 * **Vela cannot call `llvm-c` directly.**  `extern c` accepts only the scalar
 * signatures in `emit_ctype` (`int`->int64_t, `float`->double, `bool`->bool,
 * `str`->vela_str, `i32`->int32_t, `u8`->uint8_t, `None`->void), the language has
 * no pointer type, and `llvm-c` is entirely a pointer API -- `LLVMBuildAdd(builder,
 * lhs, rhs, name)`.  This file is the adapter: every argument and every result
 * crosses the boundary as one of those scalar types.
 *
 * ## What that constraint forced, and why the shape is what it is
 *
 * 1. **Handles are `int64`, not pointers.**  There is no pointer type on the Vela
 *    side, so an LLVM thing is named by an opaque integer.  `0` is never a valid
 *    handle and every function that returns one returns `0` on failure.
 * 2. **Everything is validated against a table before it reaches LLVM.**  A raw
 *    pointer cast to `int64` would let a caller hand LLVM garbage, and LLVM's
 *    answer to garbage is a C++ `assert` (in a build with assertions) or
 *    undefined behaviour (in one without) -- neither is a diagnosis.  The
 *    requirement for this layer is the opposite: *every* failure is a returned
 *    status plus a message.  So a handle is an index into a per-module table of
 *    real pointers, with a kind tag (type / value / block / signature / argument
 *    list), and a bad handle is `VSHIM_ERR_ARG` and a sentence.
 * 3. **A handle is never reused, and never silently retargeted.**  A compiled
 *    program produces tens of thousands of values; if a freed slot could be handed
 *    out again, a stale handle would quietly name a different instruction, which is
 *    the one failure mode worse than a crash.  The slot count only grows, a used-up
 *    signature or argument list is *marked* consumed (using it again is an error,
 *    not a surprise), and closing a module frees the whole table at once, so
 *    `program > program > program` in one process leaks nothing.
 * 4. **Signatures and argument lists are built one item at a time.**
 *    `LLVMFunctionType` and `LLVMBuildCall2` take C arrays of pointers, which the
 *    Vela side cannot build.  `vshim_sig_begin`/`vshim_sig_param`/`vshim_sig_finish`
 *    and `vshim_arglist_begin`/`vshim_arglist_add`/`vshim_call` are the same
 *    builders with the array kept on this side of the boundary.
 * 5. **Strings carry their length in and get a NUL on the way to LLVM.**  A `str`
 *    is `{ const uint8_t *data; int64_t len; }` -- it may hold a NUL and need not be
 *    NUL-terminated -- while `LLVMAddFunction` and friends want a `const char *`.
 *    So a name (and a string literal's *bytes*) arrives as a `str` and this file
 *    copies it into a bounded, NUL-terminated buffer, or refuses with a message if
 *    it does not fit.  A string *literal* keeps its exact length: the global is
 *    `[len x i8]` with no added terminator, which is what the runtime's
 *    `vela_llvm_str_lit(ptr, i64 len)` expects and what `compiler/llvm/m1_probe.ll`
 *    writes by hand today.
 * 6. **The Vela-facing subset is scalar-only, and strings travel through a byte
 *    buffer.**  `str` is deliberately *not* a type the language will accept at an
 *    `extern c` boundary, and the reason is worth writing down where the next person
 *    will read it: a `str` is a length plus a pointer into Vela's own string region,
 *    not a `char *`.  If a `str` parameter were allowed then
 *
 *        extern c def strlen(s: str) -> int
 *
 *    would compile, and the call would pass a 16-byte `vela_str` struct where the
 *    real `strlen` wants a pointer -- silently wrong, with C converting a pointer to
 *    an integer without a word.  Allowing it to save some plumbing would reopen
 *    exactly that hole.  So: every name, every literal's bytes, every output path and
 *    every message coming back goes through the shim-owned byte buffer below, one
 *    `u8` per call.  The `str`-taking and `str`-returning functions are kept and are
 *    *correct* -- a C caller uses them (and the driver in
 *    `tools/llvm-shim-probe.ps1` proves both spellings produce identical bytes) --
 *    but the subset the compiler may declare is the scalar one, and `*_buf` is its
 *    spelling of every function that needed a string.
 *
 * ## The pieces of LLVM this layer depends on, and the ABI facts behind them
 *
 * Measured on this machine (Windows, LLVM 23.1.1, MSVC x64 ABI); the measurements
 * are in `compiler/llvm/m1_probe.ll`, `compiler/llvm/phase2_spike.c` and
 * `runtime/vela_llvm_runtime.c`, and they are not re-derived here:
 *
 *   * The target is initialised **before** the target machine is created.  Omitting
 *     that step produces a triple that looks right and a NULL target machine -- the
 *     first trap `phase2_spike.c` records.
 *   * The module triple comes from `LLVMGetDefaultTargetTriple()`, never a
 *     hard-coded string; the data layout is taken from the target machine
 *     (`LLVMCreateTargetDataLayout`) rather than restated, because a data layout
 *     that disagrees with the triple is a wrong answer, not a formatting choice.
 *   * `vela_str` is a 16-byte struct that the Microsoft x86-64 ABI passes **by
 *     reference** and returns **through a hidden pointer**.  `vshim_fn_sret_param`
 *     exists precisely so the emitter can declare the runtime's
 *     `void @vela_llvm_str_lit(ptr sret(%vela_str), ptr, i64)`; the by-value
 *     spelling looks right and does not link.
 *
 * ## The DLL is a real dependency, on purpose
 *
 * The shim links `lib\LLVM-C.lib` and, at run time, needs **`LLVM-C.dll` beside the
 * executable** (or on `PATH`) -- `bin\LLVM-C.dll` is 74,159,616 B.  That is the same
 * kind of dependency `rustc` has on its own LLVM, and the plan's step 5 makes it
 * explicit: `vm.exe` carries the code generator and the DLL sits in the compiler's
 * own directory, so nothing lands in a user's project.  Without the DLL the process
 * fails at load with a Windows error before `main`, which is why the probe script
 * copies it beside its test program instead of relying on `PATH`.
 *
 * ## Naming, and what is deliberately *not* here
 *
 * The prefix is `vshim_`, not `vela_llvm_`.  `runtime/vela_llvm_runtime.c` already
 * owns `vela_llvm_*` -- those are the symbols the *emitted program* calls -- and
 * `vm.exe` links both.  Two families that differ by one word is how this project has
 * produced its worst mistakes; `vshim_` cannot be confused with either.
 *
 * Not implemented yet, each for a reason rather than an oversight:
 *   * **Variadic calls.**  `printf`-style call sites are refused with a message
 *     rather than emitted half-right; `m1_probe.ll` needs none, and the plan's
 *     vararg rules (repeating the marker, `fpext` before a variadic call) are a
 *     small design of their own.
 *   * **Non-host triples.**  One target machine, for the host, created once.  A
 *     cross-compiling `vm.exe` is a different feature.
 *   * **Thread safety.**  One module at a time, one thread; the error slot is
 *     process-wide.  `vm.exe` is a batch compiler.
 *   * **Path encoding.**  A path handed to `vshim_emit_object` is forwarded to
 *     LLVM, which interprets it as UTF-8 and converts it to UTF-16 on Windows.  A
 *     path produced by this machine's ANSI code page (936) can therefore encode
 *     incorrectly.  This is *flagged, not solved*: it needs a measurement with a
 *     non-ASCII directory, not a guess, and the scratch directories the build
 *     actually uses are ASCII.
 *
 * Build (development time only -- the product path never compiles C):
 *
 *     cl /nologo /std:c11 /W3 /I <llvm>\include /I runtime /c runtime\vela_llvm_shim.c
 *
 * See `tools/llvm-shim-probe.ps1` for the differential proof that this API is
 * enough to build the M1 program.
 */
#ifndef VELA_LLVM_SHIM_H
#define VELA_LLVM_SHIM_H

#include <stdbool.h>
#include <stdint.h>

/* `str` is not this file's type to define.  A Vela `str` is `vela_str`, and the
 * layout -- `const uint8_t *data; int64_t len` -- has one source of truth:
 * `runtime/vela_runtime.h`, which the C backend, the emitted IR runtime and the
 * checker all already agree with.  Including it here means the shim's `str`
 * arguments are *literally* the runtime's, so a `vela_str` built by `vela_str_lit`
 * in a test driver and a `str` literal in a Vela program are the same bytes. */
#include "vela_runtime.h"

/* --------------------------------------------------------------- return codes
 *
 * Every fallible function returns one of these as an `i32`, or -- when its result
 * is a handle -- returns `0` and records the same kind of message.  `vshim_last_error`
 * is where the message lives; it is cleared at the *start* of every fallible call,
 * so a message can never be left over from an earlier failure and read as if it
 * belonged to a later success.
 */
enum {
    VSHIM_OK            = 0,  /* the call did what it says */
    VSHIM_ERR_ARG       = 1,  /* bad handle, wrong-kind handle, consumed handle, or a null argument */
    VSHIM_ERR_STATE     = 2,  /* used out of order: no `vshim_open`, a closed module, no target machine */
    VSHIM_ERR_TARGET    = 3,  /* this LLVM cannot produce code for the host triple */
    VSHIM_ERR_LLVM      = 4,  /* an `llvm-c` call returned NULL */
    VSHIM_ERR_VERIFY    = 5,  /* the module does not verify; the message is the verifier's */
    VSHIM_ERR_EMIT      = 6,  /* the object file could not be written; the message is LLVM's */
    VSHIM_ERR_TOO_LONG  = 7,  /* a name, path or IR dump exceeded a fixed cap */
    VSHIM_ERR_NO_MEMORY = 8   /* a shim allocation failed */
};

/* Fixed caps, all of them checked.  They exist because the boundary has no
 * pointers: a buffer that cannot be sized from the other side has to be bounded on
 * this side and reported honestly when it overflows. */
#define VSHIM_MESSAGE_CAP 1024    /* error message, NUL-terminated */
#define VSHIM_NAME_CAP    256     /* an LLVM name: 255 bytes + NUL */
#define VSHIM_PATH_CAP    1024    /* an output path: 1023 bytes + NUL */
#define VSHIM_IR_CAP      65536   /* the whole-module IR dump */
#define VSHIM_MAX_PARAMS  20      /* 16 user parameters + optional sret + closure env, with margin */

/* --------------------------------------------------------- comparison kinds
 *
 * `vshim_build_icmp`'s predicate.  The values are this shim's, not LLVM's enum
 * order, so they stay stable across LLVM versions; they are mapped explicitly in
 * the implementation.  The two the language's own checks need are spelled out in
 * `compiler/LLVM_PLAN.md`: the bounds check is **unsigned** (`icmp uge i64`, so a
 * negative index is caught) and overflow is decided by comparing operands, never by
 * an `nsw`/`nuw` flag. */
enum {
    VSHIM_CMP_EQ  = 0,   /* a == b */
    VSHIM_CMP_NE  = 1,   /* a != b */
    VSHIM_CMP_SLT = 2,   /* a <  b, signed   */
    VSHIM_CMP_SLE = 3,   /* a <= b, signed   */
    VSHIM_CMP_SGT = 4,   /* a >  b, signed   */
    VSHIM_CMP_SGE = 5,   /* a >= b, signed   */
    VSHIM_CMP_ULT = 6,   /* a <  b, unsigned */
    VSHIM_CMP_ULE = 7,   /* a <= b, unsigned */
    VSHIM_CMP_UGT = 8,   /* a >  b, unsigned */
    VSHIM_CMP_UGE = 9    /* a >= b, unsigned -- the bounds check */
};

/* ------------------------------------------------- float comparison kinds
 *
 * `vshim_build_fcmp`'s predicate, and the values are this shim's for the same
 * reason as the integer ones.  These six are the ones C's relational operators
 * mean, and that is the whole requirement: the differential test compares a
 * program built by this layer with the same program built by the C back end,
 * byte for byte, so a float comparison here has to answer what `a < b` answers
 * in C for every input -- including a NaN.
 *
 * Which is why the two "obvious" LLVM spellings are not used for two of them.
 * C's `!=` is **true** when either operand is a NaN, and LLVM's `one` ("ordered
 * and not equal") is **false** there; C's `==` is false for a NaN, and `ueq`
 * would be true.  So `NE` maps to `une` and `EQ` to `oeq`, and the four
 * relational ones map to their ordered forms, which is what `olt`/`ole`/`ogt`/
 * `oge` are.  Getting this wrong is invisible on every input a test is likely to
 * carry, and wrong on exactly the input a checked language is supposed to get
 * right. */
enum {
    VSHIM_FCMP_EQ = 0,   /* a == b, ordered   */
    VSHIM_FCMP_NE = 1,   /* a != b, unordered: true when either side is a NaN, as in C */
    VSHIM_FCMP_LT = 2,   /* a <  b, ordered   */
    VSHIM_FCMP_LE = 3,   /* a <= b, ordered   */
    VSHIM_FCMP_GT = 4,   /* a >  b, ordered   */
    VSHIM_FCMP_GE = 5    /* a >= b, ordered   */
};

/* ============================================================== lifecycle ====
 *
 * `vshim_open` must be called before any module exists, and it is the step that
 * "a helpful tutorial usually omits": without it the triple looks right and the
 * target machine is NULL.  It is idempotent, so calling it twice costs nothing.
 */

/* Initialize the host target and create the target machine (host triple,
 * `LLVMCodeGenLevelDefault`, default relocation model and code model -- what
 * `phase2_spike.c` measured).  Returns `VSHIM_OK` or `VSHIM_ERR_TARGET`. */
int32_t vshim_open(void);

/* Dispose the target machine.  Modules already created stay alive but can no
 * longer be emitted; `vshim_open` starts a fresh one.  Called at process exit, or
 * never -- a compiler that exits immediately leaks nothing that matters. */
int32_t vshim_shutdown(void);

/* ================================================================ modules ===
 *
 * One module is one LLVM context, one LLVM module and one IR builder, so the Vela
 * side never has to carry three handles to do one job.  `vshim_module_close` frees
 * all three and invalidates every handle that belonged to them.
 */

/* Open a module named by `name` (a diagnostic name; any bytes, no NUL required,
 * 255 bytes maximum).  Returns the module handle, or `0` with a message. */
int64_t vshim_module_open(vela_str name);

/* Close a module: dispose the builder, the module and the context, drop the handle
 * table.  Every other handle from that module becomes permanently invalid and says
 * so instead of dereferencing freed memory.  Returns `VSHIM_OK`, `VSHIM_ERR_ARG`
 * (not a module handle) or `VSHIM_ERR_STATE` (already closed). */
int32_t vshim_module_close(int64_t module);

/* ============================================================ diagnostics ====
 *
 * A message is not an afterthought here: it is the *only* thing that makes a
 * failure actionable, because the caller cannot inspect LLVM's own error objects.
 */

/* The message for the most recent failure, or an empty `str` if the last fallible
 * call succeeded.  The bytes live in a shim-owned buffer that is valid until the
 * next shim call; copy it if it must outlive that. */
vela_str vshim_last_error(void);

/* The triple every module is built for, as returned by
 * `LLVMGetDefaultTargetTriple` and verified by looking up a target for it.  Empty
 * before `vshim_open`. */
vela_str vshim_host_triple(void);

/* The module as LLVM IR text, for reading and diffing -- the phase-1 habit of
 * being able to *see* the IR, without shipping an `.ll` anywhere near a user's
 * source.  Truncated to `VSHIM_IR_CAP` bytes with a trailing note if the module is
 * larger than that; it is a debugging aid, not a serialization format. */
vela_str vshim_module_ir(int64_t module);

/* ================================================================== types ====
 *
 * Types are per-module (LLVM types belong to a context) and the primitives are
 * created once and reused, so calling `vshim_type_i64` in a loop is cheap and does
 * not grow the handle table.
 */

int64_t vshim_type_void(int64_t module);
int64_t vshim_type_i1(int64_t module);    /* `bool`'s IR type, and an icmp result */
int64_t vshim_type_i8(int64_t module);
int64_t vshim_type_i32(int64_t module);   /* `i32`, e.g. argc and `main`'s return */
int64_t vshim_type_i64(int64_t module);   /* `int` */
int64_t vshim_type_f64(int64_t module);   /* `float` */
int64_t vshim_type_f32(int64_t module);   /* `f32`, the element of `Array[f32, N]` */
int64_t vshim_type_ptr(int64_t module);   /* an opaque pointer, address space 0 */
int64_t vshim_type_str(int64_t module);   /* `{ ptr, i64 }` -- the ABI type of `str` */
/* The ABI byte size of a type in this module: a closure copies a captured
 * value by value into its environment, and the copy needs the number of bytes
 * the type actually occupies in the module's own data layout (a struct of a
 * `bool` and an `i64` is not the sum of its fields). */
int64_t vshim_type_size(int64_t module, int64_t type);
/* An LLVM array type: `count` elements of `element_type`.  This is a type
 * constructor only -- it allocates nothing.  The generated async executor uses
 * it for the 272-byte `jmp_buf` + linkage frame, so the frame can be an aligned
 * stack alloca whose words the generated code addresses through a pointer. */
int64_t vshim_type_array(int64_t module, int64_t element_type, int64_t count);

/* A signature, built one parameter at a time; see design note 4 at the top of this
 * file.  `vshim_sig_finish` returns a function *type* handle, and consumes the
 * signature handle.  `vshim_sig_abandon` frees a signature that is not going to be
 * finished (an error path in the emitter).  `vshim_sig_param` fails, with a
 * message, past `VSHIM_MAX_PARAMS`. */
int64_t vshim_sig_begin(int64_t module, int64_t return_type);
int32_t vshim_sig_param(int64_t signature, int64_t parameter_type);
/* Mark the signature being built as variadic before finishing it.  This is an
 * ABI shape for C variadic entry points (for example printf), not a Vela
 * language feature: callers still build and type-check every explicit
 * argument at the call site. */
int32_t vshim_sig_vararg(int64_t signature);
int64_t vshim_sig_finish(int64_t signature);
int32_t vshim_sig_abandon(int64_t signature);

/* ============================================================== functions ====
 *
 * `declare` and `define` are the same LLVM call: a function becomes a definition
 * when it gets a body -- a basic block with instructions and a terminator.  Both
 * names exist because the emitter reads better with them, and because "declare then
 * define" is the distinction that matters to a reader, not to LLVM.
 */

int64_t vshim_fn_declare(int64_t module, vela_str name, int64_t signature_type);
int64_t vshim_fn_define(int64_t module, vela_str name, int64_t signature_type);

/* Parameter `index` (0-based) of a function, as a value.  Works for a declaration
 * too, which is how a forward declaration's parameters reach a call site. */
int64_t vshim_fn_param(int64_t function, int64_t index);

/* Mark parameter `index` as `sret(<sret_type>)`, the hidden return pointer of the
 * Microsoft x86-64 ABI.  This is the shape of `vela_llvm_str_lit`:
 *
 *     declare void @vela_llvm_str_lit(ptr sret(%vela_str), ptr, i64)
 *
 * The parameter itself must be a pointer (the storage the callee fills in) and
 * `sret_type` is the type it points at -- `vshim_type_str` for `str`.  Returns
 * `VSHIM_OK`, `VSHIM_ERR_ARG` or `VSHIM_ERR_LLVM` (an LLVM built without the `sret`
 * attribute kind, which is a fact about the toolchain, not a caller mistake). */
int32_t vshim_fn_sret_param(int64_t function, int64_t index, int64_t sret_type);

/* Give a function internal linkage.  The compiler emits a few helpers for its
 * own lowered builtins as LLVM IR; they are implementation details of that
 * object and must not become exported symbols.  The function must belong to a
 * live module and have been declared or defined through this shim. */
int32_t vshim_fn_set_internal(int64_t function);

/* Mark a function `returns_twice`, the LLVM attribute a `setjmp`-like entry
 * needs so the optimiser does not assume every call returns at most once.  The
 * runtime executor calls the UCRT's `_setjmp` directly through this mark; the
 * shim does not implement setjmp, it only records the ABI fact. */
int32_t vshim_fn_set_returns_twice(int64_t function);

/* ==================================================== constants and globals ===
 *
 * M1 needs exactly two of these: a string literal and the folded constant `1 + 2`.
 * The arithmetic that produced `3` is the *front end's* job -- the corpus already
 * proves folding -- so no add instruction appears in the M1 program at all.
 */

int64_t vshim_const_i64(int64_t module, int64_t value);
int64_t vshim_const_i32(int64_t module, int64_t value);
int64_t vshim_const_f64(int64_t module, double value);
int64_t vshim_const_bool(int64_t module, bool value);

/* A string literal: a private, constant, address-insignificant global array of
 * exactly `bytes.len` bytes -- no terminator added, so the length the runtime is
 * told is the length in the object.  Returns the global, whose type is a pointer;
 * with opaque pointers that value goes straight into a `ptr` parameter, which is
 * what `str_lit`'s second argument is. */
int64_t vshim_string_global(int64_t module, vela_str name, vela_str bytes);

/* A mutable, zero-initialised global array of `count` values of `element_type`.
 * The name is the caller's debugging identity (LLVM will uniquify a collision)
 * and the returned handle is a pointer to the first element.  This is an LLVM
 * builder primitive, not a language allocation: the emitter decides what the
 * storage means and when it is read or written. */
int64_t vshim_global_zero(int64_t module, vela_str name, int64_t element_type, int64_t count);

/* The same mutable zero-initialised global with *external* linkage.  State that
 * the generated code and a linked C object both read and write (the shared
 * async executor's queue and frame pointers) is defined by the generated
 * module, so its symbol has to be visible to the linker; this is that global.
 * The name is therefore the symbol name, not only a debugging aid. */
int64_t vshim_global_ext(int64_t module, vela_str name, int64_t element_type, int64_t count);

/* ================================================= basic blocks, flow, body ===
 *
 * The builder sits at the end of a block that `vshim_pos_at_end` chose; every build
 * call appends there.  A block that already ends in a terminator is reported as a
 * caller error (`VSHIM_ERR_ARG`, naming the block) rather than being allowed to
 * produce a module that fails verification later with a message that points at
 * nothing useful.
 */

/* Append an empty block to `function`. */
int64_t vshim_block_append(int64_t module, int64_t function, vela_str name);

/* Point the builder at the end of `block`. */
int32_t vshim_pos_at_end(int64_t module, int64_t block);

int32_t vshim_build_br(int64_t module, int64_t block);
int32_t vshim_build_cond_br(int64_t module, int64_t condition, int64_t if_true, int64_t if_false);
int32_t vshim_build_ret(int64_t module, int64_t value);
int32_t vshim_build_ret_void(int64_t module);

/* ==================================================== memory and arithmetic ===
 *
 * `alloca` is not optional even for M1: `str_lit` writes its result *through* a
 * pointer, so the program needs a stack slot to hand it.  The arithmetic is here
 * because `if`/`while` need it; the *checked* arithmetic of the language is not --
 * that is `vela_llvm_add_range` and friends, calls to the runtime, and it goes
 * through `vshim_call` like any other call.
 *
 * Operands are checked (integer for `add`/`sub`/`mul`, both the same type; floating
 * for the `f*` family; a pointer for `load`/`store`) because LLVM answers a mismatch
 * with an assertion, and an assertion is not a compiler diagnostic.
 */

int64_t vshim_build_alloca(int64_t module, int64_t type, int64_t align_bytes);
/* Same alloca, placed at the start of the current function's entry block so
 * storage used by a loop does not grow with every iteration or expression
 * evaluation. */
int64_t vshim_build_entry_alloca(int64_t module, int64_t type, int64_t align_bytes);
int64_t vshim_build_load(int64_t module, int64_t type, int64_t pointer);
int32_t vshim_build_store(int64_t module, int64_t value, int64_t pointer);

int64_t vshim_build_add(int64_t module, int64_t left, int64_t right);
int64_t vshim_build_sub(int64_t module, int64_t left, int64_t right);
int64_t vshim_build_mul(int64_t module, int64_t left, int64_t right);
/* Unchecked LLVM integer shifts; the Vela back end checks the count itself. */
int64_t vshim_build_shl(int64_t module, int64_t left, int64_t right);
int64_t vshim_build_ashr(int64_t module, int64_t left, int64_t right);
int64_t vshim_build_sdiv(int64_t module, int64_t left, int64_t right);
int64_t vshim_build_srem(int64_t module, int64_t left, int64_t right);
/* the three unchecked integer operators: `&`, `|`, `^` -- instructions, not calls: the
 * language checks overflow for `+ - * /` and has nothing to check here, which is why the
 * C back end emits the C operator itself */
int64_t vshim_build_and(int64_t module, int64_t left, int64_t right);
int64_t vshim_build_or(int64_t module, int64_t left, int64_t right);
int64_t vshim_build_xor(int64_t module, int64_t left, int64_t right);

int64_t vshim_build_fadd(int64_t module, int64_t left, int64_t right);
int64_t vshim_build_fsub(int64_t module, int64_t left, int64_t right);
int64_t vshim_build_fmul(int64_t module, int64_t left, int64_t right);
int64_t vshim_build_fdiv(int64_t module, int64_t left, int64_t right);

/* -------------------------------------------------------- width conversions
 *
 * Vela has no cast syntax.  It has two things that change a value's width, and
 * they are the only two this layer has to serve: the `to_float` / `to_int`
 * builtins, and a binding whose declared kind is narrower than the arithmetic
 * the language does with it (`u8` and `i32`, the two integer kinds
 * `K_U8`/`K_I32`; `int` is `i64`).  The C back end spells both the same way, as
 * C's implicit conversion -- `uint8_t vl_b = 200LL;` and `(double)vl_x` -- so a
 * conversion here has to mean what C's means, including its truncation.
 *
 * The two directions are checked here rather than left to LLVM, and that is not
 * tidiness: `LLVMBuildZExt` with a source as wide as its destination produces an
 * instruction that fails the *verifier*, with a message about a type mismatch
 * several steps away from the call that made it.  A `zext` that is not wider is
 * the caller's mistake, and the caller is the emitter.
 *
 * `sitofp`/`fptosi` are the signed forms, because that is what the C back end's
 * `(double)` and `(int64_t)` casts are (`fptosi` is C's float-to-integer cast:
 * undefined for a value that does not fit, exactly as C's is).
 */

/* Integer -> floating point.  `value` must be an integer and `dest_type` a
 * float; the result is the converted value. */
int64_t vshim_build_sitofp(int64_t module, int64_t dest_type, int64_t value);

/* Floating point -> integer, truncating toward zero, as C's cast does. */
int64_t vshim_build_fptosi(int64_t module, int64_t dest_type, int64_t value);

/* `fpext` and `fptrunc`: the two conversions `Array[f32, N]` needs on every element --
 * a read widens f32 to the language's `float` and a write narrows it back.  Both check
 * their direction for the reason the integer casts do. */
int64_t vshim_build_fpext(int64_t module, int64_t dest_type, int64_t value);
int64_t vshim_build_fptrunc(int64_t module, int64_t dest_type, int64_t value);

/* Zero- and sign-extension: the destination must be *wider* than the value's own
 * type.  `zext` is what a `u8` read as a value is (200 stays 200, not -56);
 * `sext` is what an `i32` read as a value is. */
int64_t vshim_build_zext(int64_t module, int64_t dest_type, int64_t value);
int64_t vshim_build_sext(int64_t module, int64_t dest_type, int64_t value);

/* Truncation: the destination must be *narrower*.  This is what storing into a
 * narrow binding is, and it is where `u8` wraps -- `200 + 55` fits, and
 * `200 + 100` truncates to 44, which is what the C back end's `uint8_t vl_b +=
 * 100LL` does with the same program. */
int64_t vshim_build_trunc(int64_t module, int64_t dest_type, int64_t value);

/* The three conversions an enum's payload cells need, and nothing else in this
 * back end does.
 *
 * A payload cell is one `i64` whatever it holds -- that is what lets one union
 * layout serve every variant of an enum -- so a `str` payload's two halves (a
 * pointer and a length) and a `float` payload's bits have to change type on the
 * way in and again on the way out:
 *
 *     str -> cell:    ptrtoint(ptr, i64)      cell -> str:    inttoptr(i64, ptr)
 *     float -> cell:  bitcast(f64, i64)       cell -> float:  bitcast(i64, f64)
 *
 * Each checks the direction it is used for, for the reason the casts above do:
 * a `ptrtoint` whose destination is a float is an LLVM assertion, and an
 * assertion is not a diagnosis. */
int64_t vshim_build_ptrtoint(int64_t module, int64_t dest_type, int64_t value);
int64_t vshim_build_inttoptr(int64_t module, int64_t dest_type, int64_t value);
int64_t vshim_build_bitcast(int64_t module, int64_t dest_type, int64_t value);

/* `predicate` is one of the `VSHIM_CMP_*` values; the result is `i1`, which is what
 * `vshim_build_cond_br` requires. */
int64_t vshim_build_icmp(int64_t module, int32_t predicate, int64_t left, int64_t right);

/* The same for two *floating-point* operands, with a `VSHIM_FCMP_*` predicate.
 * `vshim_build_icmp` is integer-only on purpose: a float compared with an
 * integer predicate would compare bit patterns, which is a wrong answer that
 * looks like a working program on almost every input. */
int64_t vshim_build_fcmp(int64_t module, int32_t predicate, int64_t left, int64_t right);

/* `condition ? if_true : if_false`, with `condition` an `i1` and both arms the
 * same type.  This is what `min_int(a, b)` is, and the shim exposes no `phi` on
 * purpose -- a `select` needs no block and cannot get a block's edges wrong.
 *
 * One difference from the C back end is worth stating where it will be read:
 * C's `?:` short-circuits, and the C back end's `min_int(a, b)` therefore
 * evaluates *both* arms twice when the chosen one wins.  Both arms of a `select`
 * are already-built values here, so each operand is evaluated once -- which is
 * what the interpreter does with the same program, and observable only when an
 * operand has a side effect (a call that prints), which no `min_int`/`max_int`
 * operand in the corpus has. */
int64_t vshim_build_select(int64_t module, int64_t condition, int64_t if_true, int64_t if_false);

/* The address of element `index` of the array `pointer` points at, where every
 * element is `element_type`.  This is `LLVMBuildGEP2`, and it is the one thing the
 * note below used to list as "not implemented yet ... arrives with whichever
 * milestone needs it": reading `a[i]` out of an array cannot be done without it, so
 * the milestone that needs it is the array milestone, and this is it.
 *
 * The index is **not** checked here and must not be: the language's bounds check is
 * a call to `vela_llvm_bounds_check` made by the emitter, so that one place decides
 * what an out-of-range index means for both back ends.  A GEP with a bad index is
 * how a checked language silently loses the check. */
int64_t vshim_build_gep(int64_t module, int64_t element_type, int64_t pointer, int64_t index);

/* The address of field `index` of the struct `pointer` points at.  This is the
 * second and last thing a pointer is needed for, and it is why `p.x` had no
 * lowering until now: `vshim_build_gep` above builds a *single*-index GEP, which
 * is an array element address (`p + index * sizeof(T)`), while a field address is
 * the two-index form `getelementptr T, ptr p, i32 0, i32 index` -- the leading
 * zero steps through the pointer, and the second index is the field.  Asking for
 * the field with the one-index call would compute `p + index * sizeof(struct)`,
 * i.e. a valid-looking pointer to another object entirely.
 *
 * `struct_type` must be a struct this layer created and gave a body to, and
 * `index` must be one of its fields: LLVM's own answer to an out-of-range field
 * index is an assertion, and this layer's answer is a status and a sentence.
 *
 * Like the array GEP, this only computes an address -- no bounds check, no
 * load -- so the emitter decides what it reads and when. */
int64_t vshim_build_gep_field(int64_t module, int64_t struct_type, int64_t pointer, int64_t index);

/* A *named* struct type, created with no body and given one field at a time.
 *
 * Two calls rather than one that takes a list of field types, and that is what
 * makes a struct expressible whose IR layout can name itself: the type has to
 * exist before its own field list can mention it.  A body that is set a second
 * time is refused (`VSHIM_ERR_STATE`), because a re-laid-out type would change
 * the meaning of values already built against the first layout.
 *
 * A struct with no fields at all is legal and is what `vshim_type_ptr` is not:
 * an opaque struct is a distinct type with a distinct identity, which is what a
 * struct value's `load`/`store` pair needs in order to be one instruction.
 *
 * The name comes through the byte buffer, like every other name. */
int64_t vshim_struct_type_opaque_buf(int64_t module);
int32_t vshim_struct_set_body(int64_t module, int64_t struct_type, int64_t field_type);

/* ================================================================== calls ====
 *
 * An argument list is built one value at a time and handed to `vshim_call`, which
 * checks the arity and every argument type against the callee before LLVM sees it,
 * then consumes the list.  Arity and type mismatches are the commonest emitter bug
 * and the least pleasant LLVM failure; here they are `VSHIM_ERR_ARG` and the
 * argument number.
 *
 * `vshim_call` returns the call's value.  A `void` call still has one (the call
 * instruction), so `0` means failure, never "the call returned nothing".
 *
 * The sret call is not a special case: `vela_llvm_str_lit` is declared with
 * `vshim_fn_sret_param`, and its first argument is the `alloca`'d `str` slot.
 */

int64_t vshim_arglist_begin(int64_t module);
int32_t vshim_arglist_add(int64_t arguments, int64_t value);
int32_t vshim_arglist_abandon(int64_t arguments);
int64_t vshim_call(int64_t arguments, int64_t function);

/* A call through a *value*: `g(2)` where `g` is a parameter or a binding of
 * function type.
 *
 * `vshim_call` takes the handle of a function the module *declares*, and
 * `LLVMGlobalGetValueType` is what tells it the signature; a value has no such
 * global, so the signature has to come from the caller -- `function_type` is the
 * `LLVMFunctionType` the signature builders produced (`vshim_sig_begin` ...
 * `vshim_sig_finish`) and `callee` is the function pointer itself.
 *
 * The arity and every argument's type are checked here before `LLVMBuildCall2`,
 * because a mismatch there is an LLVM assertion and an assertion is not a
 * refusal. */
int64_t vshim_call_indirect(int64_t arguments, int64_t function_type,
                            int64_t callee);

/* ================================================================= output ====
 *
 * `vshim_emit_object` verifies first, on purpose: the verifier is the thing that
 * turns "the emitter built something malformed" into a sentence naming the
 * instruction, instead of an assertion or an object that fails at link time.
 */

/* Run LLVM's verifier over the module.  `VSHIM_OK`, or `VSHIM_ERR_VERIFY` with the
 * verifier's own message. */
int32_t vshim_verify(int64_t module);

/* Run LLVM's standard `default<O2>` pipeline over the module in place.
 *
 * The emitter writes direct IR: every source operator is its own instruction,
 * every local lives in an alloca, and the only tests are the explicit language
 * checks.  This is the release pipeline that removes the bookkeeping while
 * leaving those checks intact (they are ordinary control flow, not assumptions).
 * It verifies the module first, so malformed input is a sentence rather than an
 * assertion inside a pass, and the caller verifies after it (ll_emit_ir and
 * vshim_emit_object both do) before reading or writing the result.
 *
 * Returns `VSHIM_OK`, `VSHIM_ERR_ARG` for a bad handle, `VSHIM_ERR_STATE` when
 * there is no target machine, `VSHIM_ERR_VERIFY` if the module does not verify,
 * or `VSHIM_ERR_LLVM` with LLVM's own failure message.  Deterministic for a
 * given module. */
int32_t vshim_optimize_module(int64_t module);

/* Verify, then write a COFF object for the host to `path`.  The path is the
 * caller's decision and the caller's scratch directory: nothing in this layer ever
 * chooses a file name beside a user's source.  Returns `VSHIM_OK`,
 * `VSHIM_ERR_VERIFY`, `VSHIM_ERR_EMIT` or `VSHIM_ERR_TOO_LONG` (path over
 * `VSHIM_PATH_CAP`). */
int32_t vshim_emit_object(int64_t module, vela_str path);

/* ============================================================= the byte buffer
 *
 * Design note 6 at the top of this file says why this exists: the language will not
 * accept a `str` at an `extern c` boundary, because a `str` is a length plus a
 * pointer into Vela's string region and not a `char *`, and a wrong-looking-right
 * parameter there is a silently wrong program.  So strings cross as **bytes**, one
 * per call, through a buffer this layer owns.
 *
 * The protocol is always the same:
 *
 *     1. `vshim_buf_reset()`
 *     2. one `vshim_buf_byte()` per byte -- a symbol name, a literal's bytes, an
 *        output path, whatever the `*_buf` function is about to read
 *     3. the `*_buf` function, which reads the buffer as its string
 *
 * and, in the other direction, a `*_buf` function that *returns* text (a message,
 * the host triple, a module's IR) puts it in the same buffer, where
 * `vshim_buf_read_byte()` reads it back one byte at a time.
 *
 * Cost, so this is not a leap of faith: the compiler hands the shim a few hundred
 * kilobytes of symbol names and literal bytes while compiling a program like
 * itself, which at one `u8` per call is 10^5-10^6 calls.  `tools/llvm-shim-probe.ps1`
 * measures the per-byte cost on this machine and prints it, and the self-test in its
 * driver fails if the cost is ever absurd (which is what an accidental `O(n^2)` in
 * the append path would look like).
 *
 * Which functions clear the error slot: every fallible call does, as before -- but
 * the *readers* do not, so a message can still be fetched after they run.
 * `vshim_buf_reset`, `vshim_buf_len`, `vshim_buf_read_byte`, `vshim_last_error_buf`
 * and `vshim_host_triple_buf` never clear it; that is what makes the failure path
 * of a `*_buf` call recoverable at all.
 */

/* The buffer's cap.  A working set that is larger than this is refused with
 * `VSHIM_ERR_TOO_LONG` rather than being allowed to grow without bound. */
#define VSHIM_BUF_MAX ((size_t)64 * 1024 * 1024)

/* Empty the buffer.  Binary-safe and cheap: the allocation is kept, so a compiler
 * looping over thousands of names does not allocate per name.  Never clears the
 * error slot. */
int32_t vshim_buf_reset(void);

/* Append one byte.  `b` must be 0..255; anything else is `VSHIM_ERR_ARG` with a
 * message.  Returns `VSHIM_ERR_TOO_LONG` at `VSHIM_BUF_MAX`, and
 * `VSHIM_ERR_NO_MEMORY` if the buffer cannot grow. */
int32_t vshim_buf_byte(int32_t b);

/* How many bytes are in the buffer.  Never clears the error slot, so it can be
 * called while a failure is still being reported. */
int32_t vshim_buf_len(void);

/* Byte `index`, or `-1` if `index` is negative or past the end.  Never clears the
 * error slot: this is how the sentence from `vshim_last_error_buf` is read back. */
int32_t vshim_buf_read_byte(int64_t index);

/* The `*_buf` spelling of every function that took a string.  Each reads the buffer
 * as its name / bytes / path, and each is exactly the code path its `str` sibling
 * takes -- the two spellings cannot drift, because the `_buf` one calls the other
 * with a `str` built over the buffer. */

/* `vshim_module_open(buffer as the module name)`. */
int64_t vshim_module_open_buf(void);

/* `vshim_fn_declare(buffer as the function name, signature_type)`. */
int64_t vshim_fn_declare_buf(int64_t module, int64_t signature_type);

/* `vshim_fn_define(buffer as the function name, signature_type)`. */
int64_t vshim_fn_define_buf(int64_t module, int64_t signature_type);

/* The string literal whose *bytes* are the buffer, named after `index`.
 *
 * One buffer cannot carry both a literal's bytes and its name, so the name is
 * derived from `index` (`.s<index>`) and `index` is therefore the literal's
 * identity: the emitter's string table already has exactly such an index for every
 * literal.  Repeating an index with the same bytes reuses the one global; repeating
 * it with *different* bytes adds a second global under a renamed symbol rather than
 * silently handing back the first one's bytes, which would be a wrong answer.  The
 * returned handle is the identity; the name is a debugging aid. */
int64_t vshim_string_global_buf(int64_t module, int64_t index);

/* `vshim_global_zero(module, buffer as the global's name, element_type, count)`. */
int64_t vshim_global_zero_buf(int64_t module, int64_t element_type, int64_t count);

/* `vshim_global_ext(module, buffer as the symbol name, element_type, count)`. */
int64_t vshim_global_ext_buf(int64_t module, int64_t element_type, int64_t count);

/* The same, for a constant the *emitter itself* needs (not an AST literal):
 * the bytes are the buffer and the name suffix is `.t<id>`.  The `.t` prefix
 * keeps it disjoint from every source literal's `.s<node>` name. */
int64_t vshim_string_constant_buf(int64_t module, int64_t id);
/* The buffer as a NUL-terminated constant global, named `.c<id>`, returned as a
 * pointer for calls such as a panic message. */
int64_t vshim_cstring_constant_buf(int64_t module, int64_t id);

/* `vshim_block_append(buffer as the block name, ...)`. */
int64_t vshim_block_append_buf(int64_t module, int64_t function);

/* `vshim_emit_object(module, buffer as the path)`. */
int32_t vshim_emit_object_buf(int64_t module);

/* The host triple into the buffer (replacing its contents) instead of as a `str`. */
int32_t vshim_host_triple_buf(void);

/* The module's IR into the buffer (replacing its contents) instead of as a `str`.
 *
 * The `str` spelling is a fixed 64 KiB window that truncates, because a `str` return
 * cannot allocate; this one carries the whole module and reports `VSHIM_ERR_TOO_LONG`
 * instead of truncating, because the buffer can grow.  On failure the buffer is left
 * empty, so a caller can never read stale bytes as this call's result. */
int32_t vshim_module_ir_buf(int64_t module);

/* The message for the most recent failure into the buffer (replacing its contents),
 * where `vshim_buf_read_byte` reads it back.  Does **not** clear the error slot --
 * that is the point of it: it is how the sentence survives to be read. */
int32_t vshim_last_error_buf(void);

#endif /* VELA_LLVM_SHIM_H */
