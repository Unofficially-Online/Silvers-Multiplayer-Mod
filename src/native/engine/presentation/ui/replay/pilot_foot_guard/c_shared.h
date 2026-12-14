/* ---- State ---- */

/* The guard table's index of GetUp: written at arming (UI thread), read on every GetUp call. */
static unsigned pfoot_getup_index = UINT_MAX;
/* Clicks refused here or handed to the guard: UI thread, interlocked; only the tests read it. */
static volatile LONG64 pfoot_getups_refused;
/* Players 2..N: the claim check and the count (pfslot_getups_claimed) belong to
 * players/on_foot/pilot_foot_slots.h, included before this file. */
static int pfslot_claim_ok(unsigned k);
