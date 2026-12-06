#include <unistd.h>
#include <stdlib.h>
#include <errno.h>
#include <stdint.h>
#include <__macro_PAGESIZE.h>

/*
 * Every positive call owns exactly the interval it returns. Runtime facilities
 * may grow linear memory between calls, so callers must not infer ownership
 * from a later sbrk(0) or assume that independently acquired intervals are
 * consecutive.
 */
void *sbrk(intptr_t increment) {
    if (increment == 0) {
        // The wasm spec doesn't guarantee that memory.grow of 0 succeeds.
        return (void *)(__builtin_wasm_memory_size(0) * PAGESIZE);
    }

    // We only support page-size increments.
    if (increment % PAGESIZE != 0) {
        abort();
    }

    // WebAssembly doesn't support shrinking linear memory.
    if (increment < 0) {
        abort();
    }

    uintptr_t old = __builtin_wasm_memory_grow(0, (uintptr_t)increment / PAGESIZE);

    if (old == SIZE_MAX) {
        errno = ENOMEM;
        return (void *)-1;
    }

    if (old > UINTPTR_MAX / PAGESIZE) {
        errno = ENOMEM;
        return (void *)-1;
    }
    old *= PAGESIZE;
    if ((uintptr_t)increment > UINTPTR_MAX - old) {
        /* memory.grow has already reserved this terminal interval, but its
           one-past end is not representable in the guest pointer width. Do
           not transfer an interval with a wrapping end to the caller. */
        errno = ENOMEM;
        return (void *)-1;
    }
    return (void *)old;
}
