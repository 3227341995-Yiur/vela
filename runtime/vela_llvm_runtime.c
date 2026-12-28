/* runtime/vela_llvm_runtime.c — the native runtime object now defines nothing.
 *
 * History: this translation unit used to hold the runtime the LLVM backend
 * linked every program against.  Each helper has since moved into generated
 * LLVM IR (the module's internal `vl$...` functions emitted by
 * compiler/src/llvm_backend.vel).  The last four exported C entry points were
 * the async/Promise executor:
 *
 *     vela_promise_fulfill, vela_future_await, vela_block_on, vela_task_ctl
 *
 * They — together with every static helper they shared (va_error_new,
 * va_fatal_error, va_raise, the queue enqueue helpers, va_observe,
 * va_fulfill_value, va_reject, the cancelled/task Error constructors, the
 * cancellation cascade and group child-done bookkeeping, va_group_new_inner,
 * va_group_adopt_inner, va_adopt, va_run_observer, va_run_job and its `_setjmp`
 * frame, va_drain_one, va_task_complete, va_group_wait_inner, va_expect_future,
 * and the promise fulfil/await/block_on/task_ctl bodies) — are generated as
 * internal `vl$async_*`, `vl$promise_fulfill`, `vl$future_await`, `vl$block_on`
 * and `vl$task_ctl` functions by `ll_emit_async_helpers` in the Vela-written
 * LLVM backend.
 *
 * No C wrapper, alias or compatibility export stands in for them:
 *
 *   - the FIFO queue, active frame/depth, source file and running task are
 *     module-private `vl$async_*` globals emitted by `ll_async_globals`;
 *   - the job frame is a 16-byte-aligned `[34 x i64]` stack alloca (256-byte
 *     UCRT jmp_buf at word 0, previous frame at word 32, pending Error at word
 *     33), set by the generated job runner;
 *   - the generated raise helper calls the UCRT `longjmp` directly, and the job
 *     runner calls UCRT `_setjmp` directly (declared `returns_twice`; on x64
 *     `_setjmp` is `__intrinsic_setjmp`, whose hidden second argument is the
 *     caller's RSP stored as the jump buffer's Frame — generated code passes
 *     the value of `llvm.stacksave.p0`, the same value cl passes in RDX);
 *   - observer/group/output buffers use UCRT `calloc`, payload copies use
 *     `malloc`/`memcpy`/`free`, and the two variable-length TaskGroup messages
 *     use UCRT `strlen` — all UCRT ABI, no Vela-semantics symbol in this file.
 *
 * The build still compiles this file to `build/vela_llvm_runtime.obj` and every
 * program link names that object (the driver contract is unchanged), but it
 * defines and exports nothing.  Do not put wrappers or compatibility exports
 * back here: a language semantic that reappears in C is a regression, not a
 * convenience.
 *
 * `runtime/vela_runtime.h` is no longer included here; `vela_llvm_shim.h` still
 * includes it for the `vela_str` ABI type the compiler shim reads.
 */
