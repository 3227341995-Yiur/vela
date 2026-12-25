/* runtime/vela_llvm_runtime.c — the runtime the *native* backend links against.
 *
 * The C backend does not need this file.  It emits C that `#include`s
 * `runtime/vela_runtime.h`, so every check, every boundary test and both arenas
 * are inlined into the program it builds.  The LLVM backend cannot do that: it
 * emits IR, IR cannot include a header, and every function in that header is
 * `static inline` — which means a translation unit that includes it gets a private
 * copy and **no symbol to link against**.  So the same semantics have to exist as
 * real symbols, and that is this file: the header's own functions, re-exposed under
 * names the emitted IR can call.
 *
 *     clang-cl /c runtime\vela_llvm_runtime.c /Fo<dir>\vela_llvm_runtime.obj
 *
 * It adds no second implementation of anything.  A check that exists in one
 * backend and not the other is exactly the divergence the differential test hunts
 * for, so there is one implementation — the header's — and both backends call it.
 *
 * ## Every name in this file was read, not remembered
 *
 * Each symbol below was taken from **the C backend's own output**, which is the
 * strongest evidence available: those names appear in generated C that compiles,
 * links and passes the corpus today, so the emitter already depends on their exact
 * spelling.  Two files were read to collect them:
 *
 *     tests/build/arith_basics.c   i64 / f64 / sep / nl, add/sub/mul range,
 *                                  floor_div, floor_mod, set_args, runtime_init
 *     tests/build/strings.c        str_lit, print_str, print_bool, str_eq,
 *                                  and the entry sequence itself
 *
 * The first draft of this file contained `vela_str_from_bytes` — invented rather
 * than read.  That is the mistake this project keeps paying for, in a place where
 * it costs a link error, so the rule here is: if the spelling was not seen, it is
 * not written.
 *
 * Two rules inherited from the header, which this file must not break:
 *
 *   1. **Never `abort()`.**  A failing check calls `vela_panic`, which prints to
 *      stderr and exits with `VELA_PANIC_STATUS` (2).  `abort()` raises a Windows
 *      Error Reporting dialog and turns a batch of refused programs into a pile of
 *      crash handlers; the header records that measurement.
 *   2. **`stderr` is not a global under UCRT.**  It is a macro for
 *      `__acrt_iob_func(2)`, which is why IR that writes a panic message must
 *      declare and call that function instead of declaring `@stderr` the way a
 *      MinGW-targeted emitter would.  This file may use `stderr` directly, because
 *      it is compiled as C exactly like the header is.
 */

#define VELA_NO_LLVM_WRAPPERS
#define VELA_NO_MEM_WRAPPERS
#define VELA_NO_THREAD_WRAPPERS
#include "vela_runtime.h"

/* `bool` is used below (`vela_llvm_write_text`) and in C it is
 * not a keyword: `cl /std:c11` happens to get it from its own headers, and clang
 * does not.  Measured the first time this file met clang-cl, which is the whole
 * point of building it with the compiler the LLVM backend will use:
 *
 *     vela_llvm_runtime.c(144,27): error: unknown type name 'bool'
 *
 * The header it includes is C, so this file is C, and C's `bool` comes from here. */
#include <stdbool.h>
#include <setjmp.h>

/* ------------------------------------------------------------------- startup
 *
 * The entry sequence, read off the emitted C and reproduced here because the native
 * backend has to perform the same three steps in the same order:
 *
 *     int main(int argc, char **argv) {
 *         vela_set_args(argc, argv);
 *         vela_runtime_init();
 *         vl_main();
 *         return 0;
 *     }
 *
 * `vela_runtime_init` is the one that matters: it reserves the arena and the
 * persistent string region, so the first string literal or array in the program
 * faults without it.  A native `main` that skips it dies immediately and
 * unhelpfully. */

void vela_llvm_set_args(int argc, char **argv)
{
    vela_set_args(argc, argv);
}

void vela_llvm_runtime_init(void)
{
    vela_runtime_init();
}

/* ------------------------------------------------------- bounds and arithmetic
 *
 * Argument order is the C backend's, because an order that differs between two
 * backends is a wrong answer nobody would catch by reading one of them:
 *
 *     vela_bounds_check(idx, len, file, line)     -> void
 *     vela_add_range(a, b, lo, hi, file, line)    -> int64_t   (sub, mul likewise)
 *     vela_floor_div(a, b, file, line)            -> int64_t   (never C's `/`)
 *
 * `vela_bounds_check` compares **unsigned** (`(uint64_t)idx >= (uint64_t)len`)
 * precisely so that a negative index is caught; the IR for the same test is
 * `icmp uge i64` and must not be "simplified" to a signed compare.  `lo`/`hi` are
 * the front end's interval for the result, and the helpers decide overflow from
 * the operands before adding — a `sub nsw` in the IR would be the same mistake at
 * a different level, because the operand test is what makes the check sound.
 */

/* The narrow-store check, under names the emitted IR can call: the same
 * `vela_fit_u8`/`vela_fit_i32` the C back end writes into its own output, so a
 * store that cannot represent its value stops all three paths with one sentence
 * and one exit status (SAFETY.md §3, `hole_narrowing_binding_i32`). */
/* --------------------------------------------------------------- the host surface
 *
 * The remaining host wrappers are OS-facing primitives: clock, environment and
 * the argument-vector accessors below.  Output semantics (stdout/stderr routing,
 * flush order, NaN spelling and float formatting) have moved to generated code
 * in `compiler/src/llvm_backend.vel` and call the UCRT stream ABI directly.
 *
 * A `vela_str` parameter is written *by value* here and passed by the IR as a pointer,
 * which is not a mismatch: a 16-byte struct crosses the Microsoft ABI by reference, so
 * this file's `vela_str s` and the IR's `ptr %s` are the same argument (see
 * `vela_llvm_concat` above, where the header's comment says so at length). */
double vela_llvm_now(void) { return vela_now(); }

vela_str vela_llvm_env(vela_str name) { return vela_env(name); }

/* ------------------------------------------------------------------ output
 *
 * Output is generated for each module by the Vela-written LLVM backend:
 * `vl$write_stdout`, `vl$warn_text`, `vl$warn_newline` and `vl$write_float`.
 * Those helpers call UCRT streams directly and keep the exact byte contract;
 * no output or formatting wrapper remains in this C file.
 */

/* ------------------------------------------------------------------ strings
 *
 * `str` is a `{ data, len }` pair in **permanent memory** — literals, the string
 * table, and the results of `concat`/`read_text` live in a second arena sized by
 * `VELA_PERSIST_MB`, not in the frame arena — which is why a returned string can
 * never dangle and why nothing here needs a lifetime rule. */

/* A slice, not a copy — safe for the same reason: nothing it can point at moves. */
/* `concat(a, b)` and `a + b` on two strings: the LLVM back end lowers both to
 * this one call, which is the header's `vela_concat` under an IR-reachable name,
 * so the operator and the builtin cannot disagree about what they cost. */
/* `to_str` on an int: the header's spelling under a name IR can call.  Bool
 * text is emitted as control flow and literal globals by the Vela-written
 * back end, so there is no `vela_llvm_bool_text` export here any more. */
vela_str vela_llvm_arg(int64_t i, const char *file, int line)
{
    return vela_arg(i, file, line);
}

int64_t vela_llvm_argc(void)
{
    return vela_argc();
}

/* -------------------------------------------------------------------- panic */

/* ------------------------------------------------------------------ arrays
 *
 * `vela_arena_alloc` is `static` in `runtime/vela_runtime.h` (`vela_runtime.h:125`),
 * so an object emitted by the LLVM back end has no symbol to call for an array --
 * and that one declaration was the whole reason `examples/hello.vel` could not be
 * built by that back end.  The arena is not an implementation detail of the C back
 * end: it *is* what a Vela array is (always 16-byte aligned, always zeroed,
 * released when the frame that asked for it exits), and both back ends have to
 * allocate from the same one or "an array's elements are zero" would be two
 * answers.
 *
 * So this is the same wrapper as every other function in this file: the header's
 * own function, under a name the emitted IR can call.  The signature is a pointer
 * return and a `size_t` argument, which is exactly why the *shim* could not carry
 * it: `extern c` has no pointer type, so `vm.exe` declares it as `ptr(i64)` in the
 * module it builds and never passes it across its own boundary.
 *
 * The size is `elements * sizeof(element)`, computed by the emitter -- the same
 * arithmetic the C back end writes -- so a program's arena use is identical on
 * both back ends. */
void *vela_llvm_arena_alloc(int64_t n)
{
    return vela_arena_alloc((size_t)n);
}

/* ------------------------------------------------------------ the host surface
 *
 * `write_text`, `read_text` and `run_command` are the three builtins a test
 * runner written in Vela cannot do without, and this is the same wrapper as every
 * other function here: the header's own, under a name the emitted IR can call.
 * They were the last three names missing from this file, and the reason is worth
 * one sentence, because it is *not* that they are hard: they were listed under
 * "what is still open" here, which was true when the first program that needed
 * them (`tests/cases/probes/host_roundtrip.vel`) had no emitter support at all.
 *
 * The two shapes are the ABI's, not a choice: a function that returns a `str`
 * returns a 16-byte struct through a hidden pointer, and a function that takes one
 * takes it by reference.  `vela_llvm_str_lit` above is the same shape, and the
 * emitter declares all three the same way.
 *
 * `vela_write_text` answers an `int` in the header and a `bool` in the language
 * (`builtin_kind`, emit.vel:724), which is why the cast is here rather than at a
 * call site: the conversion from "the header's answer" to "the language's answer"
 * belongs in exactly one place. */
vela_str vela_llvm_read_text(vela_str path)
{
    return vela_read_text(path);
}

bool vela_llvm_write_text(vela_str path, vela_str body)
{
    return (bool)vela_write_text(path, body);
}

/* The two filesystem answers `library/std/src/fs/mod.vel` declares `extern c`, under the names
 * the emitted IR calls.  Directory listing is not exported any more: it was never
 * called by the LLVM backend or by `fs.vel` (the standard library lists through a
 * host command until the runtime has a real result-returning listing primitive). */
int64_t vela_llvm_file_remove(const char *path)
{
    return vela_file_remove(path);
}

int64_t vela_llvm_file_rename(const char *from, const char *to)
{
    return vela_file_rename(from, to);
}

int64_t vela_llvm_run_command(vela_str cmd)
{
    return vela_run_command(cmd);
}

/* ------------------------------------------------------------ what is still open
 *
 * The real work of phase 1 is the emitter, not this file.  What this file cannot
 * settle, and the emitter must decide by measuring rather than by preference:
 *
 *   * **structs returned by value.**  `vela_str` is a struct and several functions
 *     above return one; the emitter has to declare the same signature.  This header
 *     is the authority on the layout, never a restatement of it in a plan.
 *   * **the string table and `intern`.**  This is no longer a C runtime matter:
 *     the LLVM back end emits its own module-local table and internal helper (see
 *     `ll_intern_globals` / `ll_intern_body`), so no wrapper is exported here.
 *   * **the entry symbol.**  The C backend emits `int main(int argc, char **argv)`;
 *     IR needs `i32 @main(i32, i8**)`, unmangled, and the three startup calls in the
 *     order shown at the top of this file.
 */

/* The raw-memory wrappers, exported for the IR to call.  They are the header's own
 * functions under the same names -- the header compiles them out here (VELA_NO_MEM_WRAPPERS)
 * so this file is the one definition of each -- which is what keeps the C back end and the
 * LLVM back end from disagreeing about what a store means. */
int64_t vela_alloc(int64_t n)
{
    void *p;
    if (n <= 0) return 0;
    p = malloc((size_t)n);
    return (int64_t)(intptr_t)p;
}

int64_t vela_release(int64_t p)
{
    if (p != 0) free((void *)(intptr_t)p);
    return 0;
}

int64_t vela_load_i64(int64_t p)
{
    if (p == 0) return 0;
    return *(int64_t *)(intptr_t)p;
}

int64_t vela_store_i64(int64_t p, int64_t v)
{
    if (p == 0) return 0;
    *(int64_t *)(intptr_t)p = v;
    return 1;
}

int64_t vela_load_u8(int64_t p)
{
    if (p == 0) return 0;
    return (int64_t)(*(unsigned char *)(intptr_t)p);
}

int64_t vela_store_u8(int64_t p, int64_t v)
{
    if (p == 0) return 0;
    *(unsigned char *)(intptr_t)p = (unsigned char)(v & 0xFF);
    return 1;
}

int64_t vela_copy(int64_t dst, int64_t src, int64_t n)
{
    if (dst == 0 || src == 0 || n <= 0) return 0;
    memmove((void *)(intptr_t)dst, (void *)(intptr_t)src, (size_t)n);
    return dst;
}
/* ---------------------------------------------------------------- threads */

/* The header's thread block is `static` (one translation unit per program, and the
 * header is included by both this file and the C back end's output), so the exported
 * spelling a linked program needs is defined here, calling the same implementation.
 * The C back end's programs get the wrappers from the header itself; the two are one
 * implementation with two spellings of the boundary -- the pattern the memory block
 * above already uses. */
int64_t vela_thread_spawn(int64_t fn, int64_t arg)
{
    return vela_impl_thread_spawn(fn, arg);
}

int64_t vela_thread_join(int64_t handle)
{
    return vela_impl_thread_join(handle);
}

int64_t vela_lock_new(void) { return vela_impl_lock_new(); }
int64_t vela_lock_enter(int64_t lock) { return vela_impl_lock_enter(lock); }
int64_t vela_lock_leave(int64_t lock) { return vela_impl_lock_leave(lock); }
int64_t vela_lock_free(int64_t lock) { return vela_impl_lock_free(lock); }
int64_t vela_cond_new(void) { return vela_impl_cond_new(); }
int64_t vela_cond_free(int64_t cond) { return vela_impl_cond_free(cond); }
int64_t vela_cond_wait(int64_t cond, int64_t lock)
{
    return vela_impl_cond_wait(cond, lock);
}
int64_t vela_cond_wake_one(int64_t cond)
{
    return vela_impl_cond_wake_one(cond);
}
int64_t vela_cond_wake_all(int64_t cond)
{
    return vela_impl_cond_wake_all(cond);
}
int64_t vela_cpu_count(void) { return vela_impl_cpu_count(); }
/* ------------------------------------------------ shared Promise executor
 *
 * One single-thread FIFO job queue and a shared multi-observer Promise table,
 * the compiled twin of the interpreter's `af_*` executor.  Handlers are queued
 * when a Promise settles (or immediately when registered on an already settled
 * Promise), and are never invoked inline.  `await` drives the same queue until
 * its Promise settles; `block_on` is the explicit root boundary and drains to
 * quiescence.  `async_fail` and an awaited rejection unwind with longjmp to the
 * active task's job frame, which rejects that task's Promise.
 */

typedef struct vela_async_error {
    int64_t kind;             /* 0 rejected, 1 cancelled */
    int64_t line;
    char *msg;
    int64_t len;
} vela_async_error;

typedef struct vela_promise vela_promise;
typedef struct vela_observer vela_observer;

typedef void (*vela_async_cb)(int64_t closure, void *in_ptr, void *out_ptr);

struct vela_observer {
    int kind;                 /* 0 then, 1 map, 2 flat_map, 3 recover, 4 adopt */
    vela_promise *src;
    vela_promise *dest;
    int64_t okc;
    vela_async_cb okt;
    int64_t errc;
    vela_async_cb errt;
    vela_observer *next;
};

struct vela_promise {
    int state;                /* 0 pending, 1 fulfilled, 2 rejected */
    void *data;
    int64_t size;
    int64_t expect;
    vela_async_error *err;
    vela_observer *head;
    vela_observer *tail;
};

typedef struct vela_async_job vela_async_job;
struct vela_async_job {
    int kind;                 /* 0 task start, 1 observer handler */
    void (*run)(int64_t promise, void *env);
    vela_promise *promise;
    void *env;
    vela_observer *obs;
    vela_async_job *next;
};

typedef struct vela_async_frame {
    jmp_buf env;
    struct vela_async_frame *prev;
    vela_async_error *pending;
} vela_async_frame;

static vela_async_job *g_ajob_head;
static vela_async_job *g_ajob_tail;
static vela_async_frame *g_aframe;
static int g_adept;
static const char *g_afile = "<async>";

void vela_async_set_file(const char *p)
{
    if (p != NULL) g_afile = p;
}

static vela_async_error *va_error_new(int64_t kind, int64_t line,
                                      const char *msg, int64_t len)
{
    vela_async_error *e = (vela_async_error *)malloc(sizeof(vela_async_error));
    if (e == NULL) { fputs("vela: runtime: out of memory\n", stderr); exit(2); }
    e->kind = kind;
    e->line = line;
    e->len = len < 0 ? 0 : len;
    e->msg = (char *)malloc((size_t)e->len + 1);
    if (e->msg == NULL) { fputs("vela: runtime: out of memory\n", stderr); exit(2); }
    if (e->len > 0 && msg != NULL) memcpy(e->msg, msg, (size_t)e->len);
    e->msg[e->len] = 0;
    return e;
}

static void va_fatal_error(vela_async_error *e, const char *prefix)
{
    fflush(stdout);
    fputs("\nvela: panic: ", stderr);
    if (prefix != NULL) fputs(prefix, stderr);
    if (e != NULL) {
        fwrite(e->msg, 1, (size_t)e->len, stderr);
        fprintf(stderr, "\n  at %s:%lld\n", g_afile, (long long)e->line);
    } else {
        fputc('\n', stderr);
    }
    fflush(stderr);
    exit(2);
}

static void va_raise(vela_async_error *e)
{
    if (g_aframe != NULL && g_adept > 0) {
        g_aframe->pending = e;
        longjmp(g_aframe->env, 1);
    }
    va_fatal_error(e, "unhandled async rejection: ");
}

static void va_enqueue_job(vela_async_job *j)
{
    j->next = NULL;
    if (g_ajob_tail != NULL) g_ajob_tail->next = j;
    else g_ajob_head = j;
    g_ajob_tail = j;
}

static void va_enqueue_handler(vela_observer *ob)
{
    vela_async_job *j = (vela_async_job *)calloc(1, sizeof(vela_async_job));
    if (j == NULL) { fputs("vela: runtime: out of memory\n", stderr); exit(2); }
    j->kind = 1;
    j->obs = ob;
    va_enqueue_job(j);
}

static void va_observe(vela_promise *src, vela_observer *ob)
{
    ob->next = NULL;
    if (src->tail != NULL) src->tail->next = ob;
    else src->head = ob;
    src->tail = ob;
    if (src->state != 0) va_enqueue_handler(ob);
}

static void va_notify(vela_promise *p)
{
    vela_observer *ob = p->head;
    while (ob != NULL) {
        va_enqueue_handler(ob);
        ob = ob->next;
    }
}

int64_t vela_promise_new(int64_t expect)
{
    vela_promise *p = (vela_promise *)calloc(1, sizeof(vela_promise));
    if (p == NULL) { fputs("vela: runtime: out of memory\n", stderr); exit(2); }
    p->expect = expect;
    return (int64_t)(intptr_t)p;
}

void vela_promise_fulfill(int64_t ph, void *src, int64_t size)
{
    vela_promise *p = (vela_promise *)(intptr_t)ph;
    if (p == NULL || p->state != 0) return;
    if (size < 0) size = 0;
    p->data = malloc((size_t)(size > 0 ? size : 1));
    if (p->data == NULL) { fputs("vela: runtime: out of memory\n", stderr); exit(2); }
    if (size > 0 && src != NULL) memcpy(p->data, src, (size_t)size);
    p->size = size;
    p->state = 1;
    va_notify(p);
}

static void va_reject(vela_promise *p, vela_async_error *e)
{
    if (p == NULL || p->state != 0) return;
    p->err = e;
    p->state = 2;
    va_notify(p);
}

void vela_async_start(void *run, int64_t promise, void *env)
{
    vela_async_job *j = (vela_async_job *)calloc(1, sizeof(vela_async_job));
    if (j == NULL) { fputs("vela: runtime: out of memory\n", stderr); exit(2); }
    j->kind = 0;
    j->run = (void (*)(int64_t, void *))run;
    j->promise = (vela_promise *)(intptr_t)promise;
    j->env = env;
    va_enqueue_job(j);
}

static void va_adopt(vela_promise *dest, vela_promise *src);

static void va_run_observer(vela_observer *ob)
{
    vela_promise *src = ob->src;
    vela_promise *dest = ob->dest;
    if (ob->kind == 4) {
        if (src->state == 1) {
            vela_promise_fulfill((int64_t)(intptr_t)dest, src->data, src->size);
        } else if (src->state == 2) {
            va_reject(dest, src->err);
        }
        return;
    }
    if (src->state == 1) {
        if (ob->kind == 0 || ob->kind == 1 || ob->kind == 2) {
            int64_t want = (ob->kind == 2) ? 8 : dest->expect;
            void *out = calloc(1, (size_t)(want > 0 ? want : 1));
            if (out == NULL) { fputs("vela: runtime: out of memory\n", stderr); exit(2); }
            ob->okt(ob->okc, src->data, out);
            if (ob->kind == 2) {
                int64_t fut = 0;
                memcpy(&fut, out, sizeof(fut));
                free(out);
                if (fut <= 0) {
                    vela_async_error *e = va_error_new(0, 0,
                        "flat_map callback did not return a Future", 40);
                    va_reject(dest, e);
                } else {
                    va_adopt(dest, (vela_promise *)(intptr_t)fut);
                }
            } else {
                vela_promise_fulfill((int64_t)(intptr_t)dest, out, dest->expect);
                free(out);
            }
        } else if (ob->kind == 3) {
            vela_promise_fulfill((int64_t)(intptr_t)dest, src->data, src->size);
        }
    } else if (src->state == 2) {
        if (ob->kind == 0 || ob->kind == 3) {
            int64_t want = dest->expect;
            void *out = calloc(1, (size_t)(want > 0 ? want : 1));
            int64_t errbits = (int64_t)(intptr_t)src->err;
            if (out == NULL) { fputs("vela: runtime: out of memory\n", stderr); exit(2); }
            ob->errt(ob->errc, &errbits, out);
            vela_promise_fulfill((int64_t)(intptr_t)dest, out, dest->expect);
            free(out);
        } else {
            va_reject(dest, src->err);
        }
    }
}

static void va_run_job(vela_async_job *j)
{
    if (j->kind == 0) {
        vela_async_frame frame;
        frame.prev = g_aframe;
        frame.pending = NULL;
        g_aframe = &frame;
        g_adept++;
        if (setjmp(frame.env) == 0) {
            j->run((int64_t)(intptr_t)j->promise, j->env);
        } else {
            vela_async_error *e = frame.pending;
            if (e == NULL) e = va_error_new(0, 0, "async task failed", 17);
            va_reject(j->promise, e);
        }
        g_adept--;
        g_aframe = frame.prev;
        free(j->env);
        free(j);
    } else {
        vela_observer *ob = j->obs;
        g_adept++;
        va_run_observer(ob);
        g_adept--;
        free(j);
    }
}

static void va_drain_one(void)
{
    if (g_ajob_head == NULL) return;
    vela_async_job *j = g_ajob_head;
    g_ajob_head = j->next;
    if (g_ajob_head == NULL) g_ajob_tail = NULL;
    va_run_job(j);
}

static vela_promise *va_expect_future(int64_t ph)
{
    vela_promise *p = (vela_promise *)(intptr_t)ph;
    if (p == NULL) va_raise(va_error_new(0, 0, "expected a Future value", 23));
    return p;
}

void vela_future_await(int64_t ph, void *out)
{
    vela_promise *p = va_expect_future(ph);
    while (p->state == 0) {
        if (g_ajob_head == NULL) {
            va_raise(va_error_new(0, 0,
                "`await` cannot return: the future is pending and the job queue is empty", 77));
        }
        va_drain_one();
    }
    if (p->state == 1) {
        if (out != NULL && p->size > 0) memcpy(out, p->data, (size_t)p->size);
        return;
    }
    va_raise(p->err);
}

void vela_async_fail(void *strp, int64_t line)
{
    vela_str *s = (vela_str *)strp;
    const char *data = "";
    int64_t len = 0;
    if (s != NULL) {
        data = (const char *)s->data;
        len = s->len;
    }
    vela_async_error *e = va_error_new(0, line, data, len);
    va_raise(e);
}

int64_t vela_error_kind(int64_t eh)
{
    vela_async_error *e = (vela_async_error *)(intptr_t)eh;
    return e != NULL ? e->kind : 0;
}

int64_t vela_error_line(int64_t eh)
{
    vela_async_error *e = (vela_async_error *)(intptr_t)eh;
    return e != NULL ? e->line : 0;
}

void vela_error_message(int64_t eh, void *out)
{
    vela_async_error *e = (vela_async_error *)(intptr_t)eh;
    vela_str *s = (vela_str *)out;
    if (s == NULL) return;
    if (e == NULL) {
        s->data = (const uint8_t *)"";
        s->len = 0;
    } else {
        s->data = (const uint8_t *)e->msg;
        s->len = e->len;
    }
}

int64_t vela_then(int64_t sph, int64_t okc, void *okt,
                  int64_t errc, void *errt, int64_t out_size)
{
    vela_promise *src = va_expect_future(sph);
    vela_promise *dest = (vela_promise *)(intptr_t)vela_promise_new(out_size);
    vela_observer *ob = (vela_observer *)calloc(1, sizeof(vela_observer));
    if (ob == NULL) { fputs("vela: runtime: out of memory\n", stderr); exit(2); }
    ob->kind = 0;
    ob->src = src;
    ob->dest = dest;
    ob->okc = okc;
    ob->okt = (vela_async_cb)okt;
    ob->errc = errc;
    ob->errt = (vela_async_cb)errt;
    va_observe(src, ob);
    return (int64_t)(intptr_t)dest;
}

int64_t vela_map(int64_t sph, int64_t c, void *t, int64_t out_size)
{
    vela_promise *src = va_expect_future(sph);
    vela_promise *dest = (vela_promise *)(intptr_t)vela_promise_new(out_size);
    vela_observer *ob = (vela_observer *)calloc(1, sizeof(vela_observer));
    if (ob == NULL) { fputs("vela: runtime: out of memory\n", stderr); exit(2); }
    ob->kind = 1;
    ob->src = src;
    ob->dest = dest;
    ob->okc = c;
    ob->okt = (vela_async_cb)t;
    va_observe(src, ob);
    return (int64_t)(intptr_t)dest;
}

int64_t vela_flat_map(int64_t sph, int64_t c, void *t, int64_t out_size)
{
    vela_promise *src = va_expect_future(sph);
    vela_promise *dest = (vela_promise *)(intptr_t)vela_promise_new(out_size);
    vela_observer *ob = (vela_observer *)calloc(1, sizeof(vela_observer));
    if (ob == NULL) { fputs("vela: runtime: out of memory\n", stderr); exit(2); }
    ob->kind = 2;
    ob->src = src;
    ob->dest = dest;
    ob->okc = c;
    ob->okt = (vela_async_cb)t;
    va_observe(src, ob);
    return (int64_t)(intptr_t)dest;
}

int64_t vela_recover(int64_t sph, int64_t c, void *t, int64_t out_size)
{
    vela_promise *src = va_expect_future(sph);
    vela_promise *dest = (vela_promise *)(intptr_t)vela_promise_new(out_size);
    vela_observer *ob = (vela_observer *)calloc(1, sizeof(vela_observer));
    if (ob == NULL) { fputs("vela: runtime: out of memory\n", stderr); exit(2); }
    ob->kind = 3;
    ob->src = src;
    ob->dest = dest;
    ob->errc = c;
    ob->errt = (vela_async_cb)t;
    va_observe(src, ob);
    return (int64_t)(intptr_t)dest;
}

static void va_adopt(vela_promise *dest, vela_promise *src)
{
    vela_observer *ob = (vela_observer *)calloc(1, sizeof(vela_observer));
    if (ob == NULL) { fputs("vela: runtime: out of memory\n", stderr); exit(2); }
    ob->kind = 4;
    ob->src = src;
    ob->dest = dest;
    va_observe(src, ob);
}

void vela_block_on(int64_t sph, void *out)
{
    if (g_adept > 0) {
        va_fatal_error(va_error_new(0, 0,
            "`block_on` cannot be used inside an async task or callback", 57), "");
    }
    vela_promise *p = va_expect_future(sph);
    while (g_ajob_head != NULL) va_drain_one();
    if (p->state == 0) {
        va_fatal_error(va_error_new(0, 0,
            "`block_on` cannot return: the future is pending and the job queue is empty", 77), "");
    }
    if (p->state == 2) {
        va_fatal_error(p->err, "unhandled async rejection: ");
    }
    if (out != NULL && p->size > 0) memcpy(out, p->data, (size_t)p->size);
}

/* ------------------------------------------- owned runtime handles (task-21)
 *
 * `vela_llvm_rt_new` creates a byte buffer or file handle; `vela_llvm_rt_int`
 * queries or mutates one; `vela_llvm_rt_text` copies bytes out as a Vela `str`.
 * The Vela wrappers (`std.text.String`/`TextBuilder`, collections, `std.io`)
 * carry a move-only `token` field so ordinary copies are rejected statically;
 * these raw entry points are still total for any i64 input: a bad, stale or
 * double-released handle is diagnosed as invalid (never dereferenced).
 *
 * A handle is `(slot_index + 1) << 32 | generation`.  Released slots are reused
 * only with a new generation; freed buffer memory is `free`d.  All table and
 * resource operations are serialized by one SRW lock; the last-error word is
 * thread-local because the async/thread runtimes may call in from workers. */

#include <errno.h>

typedef struct {
    uint32_t gen;
    int kind;          /* 1 = byte buffer, 2 = file */
    int alive;
    int eof;
    int mode;          /* file: 0 read, 1 write, 2 append */
    unsigned char *data;
    size_t len;
    size_t cap;
    FILE *fp;
} VelaRtSlot;

static VelaRtSlot *vela_rt_tab = NULL;
static size_t vela_rt_n = 0;
static size_t vela_rt_cap = 0;
static uint32_t vela_rt_gen = 1;
static size_t *vela_rt_free = NULL;
static size_t vela_rt_nfree = 0;
static size_t vela_rt_freecap = 0;
static SRWLOCK vela_rt_lock = SRWLOCK_INIT;
static __declspec(thread) int vela_rt_last_error = 0;

static int vela_rt_map_errno(int e)
{
    if (e == ENOENT || e == ENOTDIR) return 1;
    if (e == EACCES || e == EPERM) return 2;
    if (e == ENOMEM) return 6;
    return 3;
}

static void vela_rt_set_errno(int e)
{
    vela_rt_last_error = vela_rt_map_errno(e);
}

static uint64_t vela_rt_pack(size_t idx)
{
    uint32_t g = ++vela_rt_gen;
    if (g == 0) g = ++vela_rt_gen;
    if (g == 0) g = 1;
    vela_rt_tab[idx].gen = g;
    return (((uint64_t)(idx + 1)) << 32) | (uint64_t)g;
}

static VelaRtSlot *vela_rt_find(uint64_t h)
{
    uint64_t idx1;
    VelaRtSlot *s;
    if (h == 0) return NULL;
    idx1 = h >> 32;
    if (idx1 == 0 || idx1 > (uint64_t)vela_rt_n) return NULL;
    s = &vela_rt_tab[idx1 - 1];
    if (!s->alive) return NULL;
    if (s->gen != (uint32_t)(h & 0xffffffffu)) return NULL;
    return s;
}

static uint64_t vela_rt_alloc_slot(int kind)
{
    size_t idx;
    VelaRtSlot *s;
    if (vela_rt_nfree > 0) {
        idx = vela_rt_free[--vela_rt_nfree];
    } else {
        if (vela_rt_n >= vela_rt_cap) {
            size_t nc = vela_rt_cap ? vela_rt_cap * 2 : 64;
            VelaRtSlot *nt = (VelaRtSlot *)realloc(vela_rt_tab, nc * sizeof *nt);
            if (!nt) return 0;
            vela_rt_tab = nt;
            vela_rt_cap = nc;
        }
        idx = vela_rt_n;
        vela_rt_n += 1;
    }
    s = &vela_rt_tab[idx];
    memset(s, 0, sizeof *s);
    s->kind = kind;
    s->alive = 1;
    return vela_rt_pack(idx);
}

static void vela_rt_retire(VelaRtSlot *s)
{
    size_t idx = (size_t)(s - vela_rt_tab);
    s->alive = 0;
    if (vela_rt_nfree >= vela_rt_freecap) {
        size_t nc = vela_rt_freecap ? vela_rt_freecap * 2 : 32;
        size_t *nf = (size_t *)realloc(vela_rt_free, nc * sizeof *nf);
        if (!nf) return;   /* a leaked slot is still dead, never reused unsafely */
        vela_rt_free = nf;
        vela_rt_freecap = nc;
    }
    vela_rt_free[vela_rt_nfree++] = idx;
}

static int vela_rt_buf_reserve(VelaRtSlot *s, size_t need)
{
    size_t nc;
    unsigned char *nd;
    if (need <= s->cap) return 1;
    nc = s->cap ? s->cap : 16;
    while (nc < need) {
        if (nc > ((size_t)-1) / 2) { nc = need; break; }
        nc *= 2;
    }
    nd = (unsigned char *)realloc(s->data, nc);
    if (!nd) return 0;
    s->data = nd;
    s->cap = nc;
    return 1;
}

static vela_str vela_rt_copy_str(const unsigned char *p, size_t n)
{
    uint8_t *mem;
    if (n == 0) return vela_str_empty();
    mem = (uint8_t *)vela_persist_alloc(n + 1);
    memcpy(mem, p, n);
    mem[n] = 0;
    return vela_str_lit((const char *)mem, (int64_t)n);
}

int64_t vela_llvm_rt_new(int64_t op, int64_t a, int64_t b, vela_str s)
{
    int64_t ans = 0;
    (void)b;
    AcquireSRWLockExclusive(&vela_rt_lock);
    vela_rt_last_error = 0;
    if (op == 1) {
        size_t need = a > 0 ? (size_t)a : 0;
        uint64_t h = vela_rt_alloc_slot(1);
        if (h != 0 && need > 0) {
            VelaRtSlot *slot = vela_rt_find(h);
            unsigned char *d = (unsigned char *)malloc(need);
            if (!d) {
                vela_rt_retire(slot);
                vela_rt_last_error = 6;
                h = 0;
            } else {
                slot->data = d;
                slot->cap = need;
            }
        } else if (h == 0) {
            vela_rt_last_error = 6;
        }
        ans = (int64_t)h;
    } else if (op == 2) {
        char *p;
        const char *m = "rb";
        FILE *fp;
        int mode = (int)a;
        if (mode == 1) m = "wb";
        else if (mode == 2) m = "ab";
        else if (mode != 0) {
            vela_rt_last_error = 5;
            ReleaseSRWLockExclusive(&vela_rt_lock);
            return 0;
        }
        if (s.len <= 0 || memchr(s.data, 0, (size_t)s.len) != NULL) {
            vela_rt_last_error = 5;
            ReleaseSRWLockExclusive(&vela_rt_lock);
            return 0;
        }
        p = (char *)malloc((size_t)s.len + 1);
        if (!p) {
            vela_rt_last_error = 6;
            ReleaseSRWLockExclusive(&vela_rt_lock);
            return 0;
        }
        memcpy(p, s.data, (size_t)s.len);
        p[s.len] = 0;
        errno = 0;
        fp = fopen(p, m);
        if (!fp) {
            int e = errno;
            free(p);
            vela_rt_last_error = e ? vela_rt_map_errno(e) : 3;
            ReleaseSRWLockExclusive(&vela_rt_lock);
            return 0;
        }
        free(p);
        {
            uint64_t h = vela_rt_alloc_slot(2);
            if (h == 0) {
                fclose(fp);
                vela_rt_last_error = 6;
            } else {
                VelaRtSlot *slot = vela_rt_find(h);
                slot->fp = fp;
                slot->mode = mode;
                ans = (int64_t)h;
            }
        }
    } else {
        vela_rt_last_error = 5;
    }
    ReleaseSRWLockExclusive(&vela_rt_lock);
    return ans;
}

int64_t vela_llvm_rt_int(int64_t op, int64_t h, int64_t a, int64_t b, vela_str s)
{
    uint64_t hh = (uint64_t)h;
    VelaRtSlot *slot;
    int64_t ans = 0;
    AcquireSRWLockExclusive(&vela_rt_lock);
    if (op == 17) {
        ans = vela_rt_last_error;
        ReleaseSRWLockExclusive(&vela_rt_lock);
        return ans;
    }
    vela_rt_last_error = 0;
    slot = vela_rt_find(hh);
    if (!slot) {
        vela_rt_last_error = 4;
        ReleaseSRWLockExclusive(&vela_rt_lock);
        if (op == 1 || op == 2 || op == 5 || op == 13) return -1;
        return 0;
    }
    if (op == 1) {
        ans = slot->kind == 1 ? (int64_t)slot->len : -1;
    } else if (op == 2) {
        ans = slot->kind == 1 ? (int64_t)slot->cap : -1;
    } else if (op == 3) {
        if (slot->kind == 1 && a >= 0 && a <= 255 &&
            vela_rt_buf_reserve(slot, slot->len + 1)) {
            slot->data[slot->len++] = (unsigned char)a;
            ans = 1;
        } else {
            if (slot->kind != 1 || a < 0 || a > 255) vela_rt_last_error = 5;
            else vela_rt_last_error = 6;
        }
    } else if (op == 4) {
        if (slot->kind == 1 &&
            vela_rt_buf_reserve(slot, slot->len + (size_t)s.len)) {
            if (s.len > 0) memcpy(slot->data + slot->len, s.data, (size_t)s.len);
            slot->len += (size_t)s.len;
            ans = 1;
        } else {
            vela_rt_last_error = slot->kind == 1 ? 6 : 5;
        }
    } else if (op == 5) {
        if (slot->kind == 1 && a >= 0 && (uint64_t)a < (uint64_t)slot->len)
            ans = (int64_t)slot->data[a];
        else {
            if (slot->kind != 1 || a < 0 || (uint64_t)a >= (uint64_t)slot->len)
                vela_rt_last_error = 5;
            ans = -1;
        }
    } else if (op == 6) {
        if (slot->kind == 1 && a >= 0 && (uint64_t)a < (uint64_t)slot->len &&
            b >= 0 && b <= 255) {
            slot->data[a] = (unsigned char)b;
            ans = 1;
        } else {
            vela_rt_last_error = slot->kind == 1 ? 5 : 4;
        }
    } else if (op == 7) {
        if (slot->kind == 1 && a >= 0 && (uint64_t)a <= (uint64_t)slot->len) {
            slot->len = (size_t)a;
            ans = 1;
        } else {
            vela_rt_last_error = slot->kind == 1 ? 5 : 4;
        }
    } else if (op == 8) {
        if (slot->kind == 1) {
            slot->len = 0;
            ans = 1;
        } else {
            vela_rt_last_error = 4;
        }
    } else if (op == 9) {
        if (slot->kind == 1 && a >= 0 &&
            vela_rt_buf_reserve(slot, (size_t)a)) {
            ans = 1;
        } else {
            vela_rt_last_error = slot->kind == 1 ? (a < 0 ? 5 : 6) : 4;
        }
    } else if (op == 10) {
        if (slot->kind == 1) {
            uint64_t nh = vela_rt_alloc_slot(1);
            VelaRtSlot *ns;
            if (nh == 0) {
                vela_rt_last_error = 6;
            } else {
                ns = vela_rt_find(nh);
                if (slot->len > 0) {
                    ns->data = (unsigned char *)malloc(slot->len);
                    if (!ns->data) {
                        vela_rt_retire(ns);
                        vela_rt_last_error = 6;
                        nh = 0;
                    } else {
                        memcpy(ns->data, slot->data, slot->len);
                        ns->len = slot->len;
                        ns->cap = slot->len;
                    }
                }
                ans = (int64_t)nh;
            }
        } else {
            vela_rt_last_error = 4;
        }
    } else if (op == 11) {
        int ok = 1;
        if (slot->kind == 1) {
            free(slot->data);
            slot->data = NULL;
        } else if (slot->kind == 2) {
            if (slot->fp && fclose(slot->fp) != 0) {
                int e = errno;
                vela_rt_last_error = e ? vela_rt_map_errno(e) : 3;
                ok = 0;
            }
            slot->fp = NULL;
        } else {
            ok = 0;
            vela_rt_last_error = 4;
        }
        vela_rt_retire(slot);
        ans = ok;
    } else if (op == 12) {
        if (slot->kind == 1 && a >= 0 &&
            (uint64_t)a <= (uint64_t)slot->len &&
            (uint64_t)s.len <= (uint64_t)slot->len - (uint64_t)a) {
            if (s.len > 0) memcpy(slot->data + (size_t)a, s.data, (size_t)s.len);
            ans = 1;
        } else {
            vela_rt_last_error = slot->kind == 1 ? 5 : 4;
        }
    } else if (op == 13) {
        if (slot->kind == 2 && (slot->mode == 1 || slot->mode == 2)) {
            size_t put = 0;
            if (s.len <= 0) {
                ans = 0;
            } else {
                put = fwrite(s.data, 1, (size_t)s.len, slot->fp);
                if (put != (size_t)s.len) {
                    int e = errno;
                    vela_rt_last_error = ferror(slot->fp)
                        ? (e ? vela_rt_map_errno(e) : 3) : 3;
                    if (put == 0) ans = -1;
                    else ans = (int64_t)put;
                } else {
                    ans = (int64_t)put;
                }
            }
        } else {
            vela_rt_last_error = slot->kind == 2 ? 5 : 4;
            ans = -1;
        }
    } else if (op == 14) {
        if (slot->kind == 2 && (slot->mode == 1 || slot->mode == 2)) {
            if (fflush(slot->fp) != 0) {
                int e = errno;
                vela_rt_last_error = e ? vela_rt_map_errno(e) : 3;
            } else {
                ans = 1;
            }
        } else {
            vela_rt_last_error = 4;
        }
    } else if (op == 15) {
        if (slot->kind == 2) {
            int rc = 0;
            if (slot->fp) rc = fclose(slot->fp);
            slot->fp = NULL;
            if (rc != 0) {
                int e = errno;
                vela_rt_last_error = e ? vela_rt_map_errno(e) : 3;
            }
            vela_rt_retire(slot);
            ans = rc == 0 ? 1 : 0;
        } else {
            vela_rt_last_error = 4;
        }
    } else if (op == 16) {
        if (slot->kind == 2 && slot->mode == 0) ans = slot->eof ? 1 : 0;
        else vela_rt_last_error = 4;
    } else {
        vela_rt_last_error = 5;
    }
    ReleaseSRWLockExclusive(&vela_rt_lock);
    return ans;
}

vela_str vela_llvm_rt_text(int64_t op, int64_t h, int64_t a, int64_t b, vela_str s)
{
    uint64_t hh = (uint64_t)h;
    VelaRtSlot *slot;
    vela_str ans = vela_str_empty();
    (void)s;
    AcquireSRWLockExclusive(&vela_rt_lock);
    vela_rt_last_error = 0;
    slot = vela_rt_find(hh);
    if (!slot) {
        vela_rt_last_error = 4;
    } else if (op == 1) {
        if (slot->kind == 1 && slot->len > 0)
            ans = vela_rt_copy_str(slot->data, slot->len);
        else if (slot->kind != 1)
            vela_rt_last_error = 4;
    } else if (op == 2) {
        if (slot->kind == 1 && a >= 0 && b >= a &&
            (uint64_t)b <= (uint64_t)slot->len) {
            if (b > a)
                ans = vela_rt_copy_str(slot->data + (size_t)a, (size_t)(b - a));
        } else {
            vela_rt_last_error = slot->kind == 1 ? 5 : 4;
        }
    } else if (op == 3) {
        if (slot->kind == 2 && slot->mode == 0 && a > 0) {
            unsigned char *tmp;
            size_t got;
            if ((uint64_t)a > (uint64_t)((size_t)-1)) {
                vela_rt_last_error = 5;
            } else {
                tmp = (unsigned char *)malloc((size_t)a);
                if (!tmp) {
                    vela_rt_last_error = 6;
                } else {
                    errno = 0;
                    got = fread(tmp, 1, (size_t)a, slot->fp);
                    if (got > 0) {
                        ans = vela_rt_copy_str(tmp, got);
                        if (ferror(slot->fp)) {
                            int e = errno;
                            vela_rt_last_error = e ? vela_rt_map_errno(e) : 3;
                        }
                    } else if (feof(slot->fp)) {
                        slot->eof = 1;
                    } else {
                        int e = errno;
                        vela_rt_last_error = ferror(slot->fp)
                            ? (e ? vela_rt_map_errno(e) : 3) : 3;
                    }
                    free(tmp);
                }
            }
        } else {
            vela_rt_last_error = slot->kind == 2 ? 5 : 4;
        }
    } else {
        vela_rt_last_error = 5;
    }
    ReleaseSRWLockExclusive(&vela_rt_lock);
    return ans;
}
