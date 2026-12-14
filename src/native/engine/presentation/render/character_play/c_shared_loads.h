/* Character play, part: the noload measurement, the keep-alive list and the synchronous loads. */

/* ---- No loads, a measurement ---- */

/* With noload: the distinct characters a lookup found absent, and how many of them X4's own load made
 * resident later. Checked every 30 ticks between steps. */
static uint64_t cplay_noload_keys[CPLAY_NOLOAD_KEYS];
static uint8_t cplay_noload_seen[CPLAY_NOLOAD_KEYS];
static unsigned cplay_noload_count, cplay_noload_resident;
static uint64_t cplay_noload_last = UINT64_MAX;
