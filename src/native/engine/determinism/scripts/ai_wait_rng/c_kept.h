/* AI wait RNG, part kept in C in both builds: the observer's own entry patch (an E9 jump at WaitAction's
 * Reattach entry to the thunk, written by world_wait_swap's aligned 8-byte interlocked swap under the lock of
 * world_wait.h). The core has no entry-jump site kind yet (RESHAPE/CORE-REQUESTS.md "ai_wait_rng"); the Rust
 * module calls it by its C name. */

/* The entry patch helper follows in determinism/scripts/world_wait.h. */
static int world_wait_swap(uint64_t expected, uint64_t value);
/* The observer's own entry patch (aligned 8-byte CAS, E9 to thunk+2784), under its lock. */
static int ai_wait_install(void) {
    intptr_t distance = (intptr_t)(thunk + 2784) - (intptr_t)(X4P(WORLD_WAIT_ENTRY) + 5);
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    uint64_t original, patched;
    memcpy(&original, X4P(WORLD_WAIT_ENTRY), 8);
    patched = original;
    int32_t relative = (int32_t)distance;
    ((unsigned char *)&patched)[0] = 0xe9;
    memcpy((unsigned char *)&patched + 1, &relative, 4);
    AcquireSRWLockExclusive(&world_wait_lock);
    int ok = stats.active && !world_wait_restoring && !world_wait_installed &&
             world_wait_swap(original, patched);
    if (ok) {
        world_wait_original = original;
        world_wait_patched = patched;
        world_wait_installed = 1;
    }
    ReleaseSRWLockExclusive(&world_wait_lock);
    return ok;
}
