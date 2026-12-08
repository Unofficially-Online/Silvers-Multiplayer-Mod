/* Text hash: the 64-bit FNV-1a hash of a C string.
 * It keys a stream by a script's name, so the key is the same on every PC.
 * Used by the saved-Wait RNG (world_wait_rng, ai_wait_rng) and the find RNG; always compiled in, no switch.
 * History: docs/native/history/text_hash.md */

static uint64_t world_wait_rng_hash(const char *text) {
    uint64_t value = 14695981039346656037ULL;
    for (; *text; text++) {
        value = (value ^ (unsigned char)*text) * 1099511628211ULL;
    }
    return value;
}
