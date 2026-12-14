/* TLS: X4's per-thread words that keyed draws depend on: the RNG word, the game time and the view selector.
 * Use these accessors, not inline reads of the TEB or %fs, to read or reseed an engine thread's RNG.
 * Always on: accessors without a switch. Today only the Linux gate's modules use them.
 * Limits: another thread's words only through its recorded base, while that thread is parked at a frame end.
 * History: docs/native/history/tls.md */

/* Entry points, on any engine thread at any time. Callers: the Linux gate's modules (linux/gate_*.h) and the
 * Linux branches of shared modules (determinism/random/actor_all.h, determinism/scripts/event_order.h).
 *   gate_tls_self()        the calling thread's base
 *   gate_tls_rng(base)     its RNG word, the state Random::U64State steps
 *   gate_tls_time(base)    its game time (CurTime), synced at the start of every MoveWorker iteration
 *   gate_tls_worker(base)  its view selector is 1: MoveWorker or the Pathing Manager
 * No switches. tools/dev/check_lockstep_gate_linux_sites.py reads the GATE_TLS_* offsets and pins them. */

/* ---- Offsets from a thread's base ---- */

/* Linux: from the thread pointer. Windows: in the block of TLS slot 0. */
#define GATE_TLS_LINUX_RNG (-0x2720)
#define GATE_TLS_LINUX_TIME (-0x2728)
#define GATE_TLS_LINUX_PREVIOUS_TIME (-0x2628)
#define GATE_TLS_LINUX_VIEW (-0x2620)
#define GATE_TLS_WINDOWS_RNG 0x318
#define GATE_TLS_WINDOWS_TIME 0x300
#define GATE_TLS_WINDOWS_VIEW 0x314

/* ---- Windows: the block of TLS slot 0 (the TEB's slot array) ---- */

#if defined(_WIN32)
static inline unsigned char *gate_tls_self(void) {
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    return slots ? (unsigned char *)slots[0] : NULL;
}
static inline uint64_t *gate_tls_rng(unsigned char *base) {
    return base ? (uint64_t *)(base + GATE_TLS_WINDOWS_RNG) : NULL;
}
static inline double *gate_tls_time(unsigned char *base) {
    return base ? (double *)(base + GATE_TLS_WINDOWS_TIME) : NULL;
}
static inline int gate_tls_worker(unsigned char *base) {
    return base && base[GATE_TLS_WINDOWS_VIEW] == 1;
}
#else

/* ---- Linux: the image's static TLS, at fixed offsets from the thread pointer ---- */

/* The base is the thread pointer: glibc keeps the TCB self pointer at fs:0. Tests give their own base. */
#ifdef GATE_TLS_TEST
static unsigned char *gate_tls_test_base(void);
static inline unsigned char *gate_tls_self(void) {
    return gate_tls_test_base();
}
#else
static inline unsigned char *gate_tls_self(void) {
    unsigned char *tp;
    __asm__("mov %%fs:0,%0" : "=r"(tp));
    return tp;
}
#endif
static inline uint64_t *gate_tls_rng(unsigned char *base) {
    return base ? (uint64_t *)(base + GATE_TLS_LINUX_RNG) : NULL;
}
static inline double *gate_tls_time(unsigned char *base) {
    return base ? (double *)(base + GATE_TLS_LINUX_TIME) : NULL;
}
static inline int gate_tls_worker(unsigned char *base) {
    int32_t view;
    if (!base) {
        return 0;
    }
    memcpy(&view, base + GATE_TLS_LINUX_VIEW, 4);
    return view == 1;
}
#endif
