/* vela_runtime.h — the remaining C ABI bridge.
 *
 * Host/startup, file/process IO, OS sync, arena/runtime_init, the runtime
 * handle table and the async/Promise front half are generated in LLVM IR by
 * the compiler itself.  The only C left in this header is the value type the
 * LLVM-C shim passes across its scalar boundary and the literal constructor it
 * reads:
 *
 *   - `vela_str` is `{ const uint8_t *data; int64_t len; }`; the shim reads
 *     those two fields and nothing else.
 *   - `vela_str_lit` wraps a literal pointer/length for `vshim_string_global`.
 *
 * Everything else that used to live here (checked integer arithmetic, arena
 * and persistent-string helpers, old print/emit/I/O wrappers, interning and
 * unescaping, Win32 thread/lock/condvar implementations) is unreachable from
 * the two remaining C translation units and has been deleted.  New execution
 * semantics belong in LLVM-generated helpers, not in this header.
 */
#ifndef VELA_RUNTIME_H
#define VELA_RUNTIME_H

#include <stdint.h>

typedef struct {
    const uint8_t *data;
    int64_t        len;
} vela_str;

static inline vela_str vela_str_lit(const char *p, int64_t n)
{
    vela_str s;
    s.data = (const uint8_t *)p;
    s.len = n;
    return s;
}

#endif /* VELA_RUNTIME_H */
