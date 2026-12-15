/* Ship generation keeps the spawn RNG scope around exactly one call of X4's original.
 * The caller and the first four image frames above it identify the spawn site. */
#ifndef X4MP_RUST_CREATION_TRACE_FORWARD /* the C module; Rust: src/native/rust/engine */
#include "determinism/random/creation_trace_forward/c_shared.h"
typedef uintptr_t (*creation_generate_fn)(uintptr_t, uintptr_t, uintptr_t, uintptr_t, unsigned char,
                                          uintptr_t, uintptr_t, unsigned, unsigned char, unsigned char);
static uintptr_t creation_generate_execute(creation_generate_fn original, uintptr_t caller, uintptr_t a,
                                           uintptr_t b, uintptr_t c, uintptr_t d, unsigned char e,
                                           uintptr_t f, uintptr_t g, unsigned h, unsigned char i,
                                           unsigned char j) {
    uintptr_t result = 0;
    /* native_gate_spawn_rng: g is the caller's explicit generator state. */
    spawn_rng_scope spawn;
    DWORD spawn_error = GetLastError();
    spawn_rng_begin(g, &spawn);
    SetLastError(spawn_error);
    /* The call site tells job, god and script spawns apart. */
    spawn.site = caller >= (uintptr_t)image && X4R(caller) < 0x6fa9000u ? X4R(caller) : 0;
    /* The first four image frames above the site: which of the job spawn's callers it was. */
    if (spawn.active) {
        void *frames[16];
        const USHORT n = unwind_capture(0, 16, frames, NULL);
        unsigned k = 0;
        int past = 0;
        for (USHORT f = 0; f < n && k < 4u; f++) {
            const uintptr_t a = (uintptr_t)frames[f];
            if (a < (uintptr_t)image || X4R(a) >= 0x6fa9000u) {
                continue;
            }
            if (!past) {
                past = a == caller;
                continue;
            }
            spawn.chain[k++] = (uint32_t)(X4R(a));
        }
    }
    __try {
        result = original(a, b, c, d, e, f, g, h, i, j);
    } __finally {
        spawn_error = GetLastError();
        spawn_rng_end(&spawn, !AbnormalTermination());
        SetLastError(spawn_error);
    }
    return result;
}
static __attribute__((noinline)) uintptr_t creation_generate(uintptr_t a, uintptr_t b, uintptr_t c,
                                                             uintptr_t d, unsigned char e, uintptr_t f,
                                                             uintptr_t g, unsigned h, unsigned char i,
                                                             unsigned char j) {
    return creation_generate_execute((creation_generate_fn)(thunk + CREATION_THUNK_FIRST),
                                     (uintptr_t)__builtin_return_address(0), a, b, c, d, e, f, g, h, i, j);
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/random/creation_trace_forward/rust_check.h"
#endif
#else
#include "determinism/random/creation_trace_forward/rust.h"
#endif
