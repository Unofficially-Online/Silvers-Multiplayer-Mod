/* Character play, part: the looks' draws apart, slot 18 and the idle draw on derived words. */

/* ---- The looks' draws apart (slot 18 and the idle draw) ---- */

/* 'sync' only. A body near a player starts small animations of its own and draws the time of the next one,
 * and only its drawing decides when: each client's own camera. Slot 18 and the idle draw's call run on a word
 * derived from the caller's and the tick, put back afterwards, so what the simulation draws next does not
 * depend on it. Admitted frames on the simulation thread; everything else passes through. */
static int cplay_apart; /* both in place */
static unsigned char *cplay_idle_page; /* jmp [rip] -> cplay_idle */
static uint64_t cplay_overlay_calls, cplay_overlay_drew, cplay_idle_calls;
