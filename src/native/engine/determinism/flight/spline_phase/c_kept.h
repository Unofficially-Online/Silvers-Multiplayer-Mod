/* Spline phase, kept C part: no other thread stands inside an entry's seven bytes, read from the threads the
 * thread freezer (determinism/float/portable_math.h's pmath_freeze) holds. It stays C until the core has the
 * freezer and GetThreadContext (CORE-REQUESTS "Thread freezer"); the Rust scw_switch calls it by this name.
 * Included by spline_phase.h (C) or by rust.h. */

static int scw_window_clear(void) {
    for (unsigned i = 0; i < pmath_frozen_count; i++) {
        CONTEXT c;
        memset(&c, 0, sizeof(c));
        c.ContextFlags = CONTEXT_CONTROL;
        if (!GetThreadContext(pmath_frozen[i], &c)) {
            return 0;
        }
        for (unsigned k = 0; k < SCW_ENTRIES; k++) {
            const uintptr_t entry = (uintptr_t)(X4P(scw_entries[k]));
            if (c.Rip > entry && c.Rip < entry + 7) {
                return 0;
            }
        }
    }
    return 1;
}
