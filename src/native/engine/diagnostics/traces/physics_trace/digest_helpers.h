/* ---- Digest helpers ---- */

/* Counts a failure, which stops the session at the next check. */
static int ptrace_fail(const char *why) {
    ptrace_stage = why;
    InterlockedIncrement64(&ptrace_failures);
    return 0;
}
static uint64_t ptrace_fold(uint64_t h, const uint64_t *words, unsigned n) {
    for (unsigned i = 0; i < n; i++) {
        h = lockstep_mix(h ^ words[i] ^ (uint64_t)i * 0x9e3779b97f4a7c15ULL);
    }
    return h;
}
static uint64_t ptrace_pack(const uint32_t *words, unsigned n, uint64_t *out) {
    for (unsigned i = 0; i < n; i += 2) {
        out[i / 2] = (uint64_t)words[i] | (i + 1 < n ? (uint64_t)words[i + 1] << 32 : 0);
    }
    return (n + 1) / 2;
}
