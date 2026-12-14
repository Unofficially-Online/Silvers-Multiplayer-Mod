/* RNG steps: how many steps of X4's thread random generator lead from one word to another.
 * X4's generator (Random::U64State) is a PCG: word = rotate_right(word * multiplier + increment, 30).
 * The keyed RNG modules use it to count the draws one keyed call made, for their rows and checks.
 * Always compiled in; no switch. Limits: gives up after SCRIPT_RNG_STEP_CAP steps and returns UINT32_MAX.
 * History: docs/native/history/rng_steps.md */

/* Entry point: script_rng_steps(from, to), any thread. Callers: md/script_rng.h, ai_wait_rng.h,
 * session/md_resume_rng.h, presentation/render/character_play.h and the RNG modules of determinism/random/. */

static uint32_t script_rng_steps(uint64_t from, uint64_t to) {
    for (uint32_t n = 0; n <= SCRIPT_RNG_STEP_CAP; n++) {
        if (from == to) {
            return n;
        }
        from = from * 0x5851f42d4c957f2dULL + 0x14057b7ef767814fULL;
        from = (from >> 30) | (from << 34);
    }
    return UINT32_MAX;
}
