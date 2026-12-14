/* Text hash: the 64-bit FNV-1a hash of a C string.
 * It keys a stream by a script's name, so the key is the same on every PC.
 * Used by the saved-Wait RNG (ai_wait_rng); always compiled in, no switch.
 * History: docs/native/history/text_hash.md */

#ifndef X4MP_RUST_TEXT_HASH /* the C module; Rust: src/native/rust/engine */
static uint64_t world_wait_rng_hash(const char *text) {
    uint64_t value = 14695981039346656037ULL;
    for (; *text; text++) {
        value = (value ^ (unsigned char)*text) * 1099511628211ULL;
    }
    return value;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/text_hash/rust_check.h"
#endif
#else
#include "determinism/scripts/text_hash/rust.h"
#endif
