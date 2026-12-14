/* Local audio, kept C part: the music call's entry reads its own return address (whose call it is); the
 * core offers no return address to a Rust hook yet (RESHAPE CORE-REQUESTS.md, lane ui-b, local_audio). The
 * C module includes it at its old spot, the Rust module's shell at its end. */

/* X4's music call itself: the trampoline once armed, else the pinned (or a test's) function. */
static laud_music_fn laud_music_original(void) {
    return laud_page ? (laud_music_fn)(void *)(laud_page + LAUD_PAGE_MUSIC_TRAMP) : laud_fn.music;
}
static __attribute__((noinline)) void laud_music_entry(void *state, uint32_t mode, const uint64_t *hash) {
    if (!laud_music_keep((uintptr_t)__builtin_return_address(0))) {
        return;
    }
    laud_music_original()(state, mode, hash);
}
