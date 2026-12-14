/* View scenes, kept C part (static inline, outside the switch: the Rust imports call it, the C build drops it
 * unused): what the Rust core does not offer yet (CORE-REQUESTS.md "view_scenes"): the interlocked words of a
 * zone's reference (a 32-bit compare-and-swap and increment on an X4 LONG) and the ask rows' capture of X4's
 * frames. The expressions are the C module's own, by the macros of view_scenes/types.h. */

/* A zone held across X4's anchor call, as X4's own caller holds it: state 1 -> 2, one more reference. */
static inline void vsc_zone_hold(unsigned char *zone) {
    InterlockedCompareExchange(VSC_ZONE_STATE_WORD(zone), 2, 1);
    InterlockedIncrement(VSC_ZONE_COUNT_WORD(zone));
}
/* The reference given back: the count left. */
static inline LONG vsc_zone_release(unsigned char *zone) {
    return InterlockedDecrement(VSC_ZONE_COUNT_WORD(zone));
}
/* X4's frames of the current stack (at most VSC_ASK_FRAMES of the first 40), as RVAs: how many. */
static inline unsigned vsc_ask_frames(uint32_t *rva) {
    unsigned frames = 0;
    VSC_ASK_CAPTURE(rva, frames);
    return frames;
}
