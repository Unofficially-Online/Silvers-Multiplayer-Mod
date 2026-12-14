/* Character play, part: the play (slot 17) on its keyed word. */

/* ---- The play (slot 17) ---- */

/* The key of a keyed play: the tick, the caller's word, and how many plays came from that word before in the
 * tick. The caller's word is the same on every client; the asset handles are not. The MoveWorker writes it.
 * */
static struct {
    uint64_t caller;
    uint32_t count;
} cplay_callers[CPLAY_PAIRS];
static unsigned cplay_caller_count;
