/* RtlCaptureStackBackTrace's contract (frames[0] = the caller's return address into its own function, after
 * skip frames), through the registered stub pages. */
static __attribute__((noinline)) USHORT unwind_capture(ULONG skip, ULONG capacity, void **frames,
                                                       PULONG hash) {
    CONTEXT c;
    RtlCaptureContext(&c);
    const uint64_t started = (uint64_t)__builtin_ia32_rdtsc();
    if (!unwind_clock_state && !InterlockedCompareExchange(&unwind_clock_state, 1, 0)) {
        QueryPerformanceCounter(&unwind_clock_qpc0);
        unwind_clock_tsc0 = started;
        MemoryBarrier();
        InterlockedExchange(&unwind_clock_state, 2);
    }
    if (capacity > 0xfffe) {
        capacity = 0xfffe;
    }
    const LONG64 count = InterlockedIncrement64(&unwind_captures);
    const LONG mode = unwind_fast_mode;
    USHORT n;
    if (mode && (mode == 2 || !(count & 255))) {
        CONTEXT again = c;
        void *full[UNWIND_DEPTH];
        const ULONG compared = capacity < UNWIND_DEPTH ? capacity : UNWIND_DEPTH;
        n = unwind_walk(&c, skip, capacity, frames, 1, 0);
        const USHORT m = unwind_walk(&again, skip, compared, full, 0, 1);
        InterlockedIncrement64(&unwind_fast_verified);
        if (capacity <= UNWIND_DEPTH && (m != n || memcmp(full, frames, (size_t)n * sizeof(void *)))) {
            InterlockedIncrement64(&unwind_fast_failures);
            InterlockedExchange(&unwind_fast_mode, 0);
            n = m;
            memcpy(frames, full, (size_t)m * sizeof(void *));
        }
    } else {
        n = unwind_walk(&c, skip, capacity, frames, mode != 0, 0);
    }
    if (hash) {
#ifdef X4MP_RUST_UNWIND
        *hash = unwind_frame_hash(frames, n);
#else
        ULONG h = 0;
        for (USHORT i = 0; i < n; i++) {
            h += (ULONG)(uintptr_t)frames[i];
        }
        *hash = h;
#endif
    }
    InterlockedExchangeAdd64(&unwind_walk_tsc, (LONG64)((uint64_t)__builtin_ia32_rdtsc() - started));
    return n;
}
