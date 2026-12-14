/* Traffic rows, part: the join notes and the received records. */

static tp_active_note tp_active_notes[TP_ACTIVE_SLOTS];
static tp_active_rec tp_active_rx[TP_ACTIVE_RX];
static unsigned tp_active_nrx, tp_active_nnotes;
static SRWLOCK tp_active_lock = SRWLOCK_INIT;
static volatile LONG64 tp_active_switched, tp_active_extra, tp_active_mismatch, tp_active_full;
static uint64_t (*tp_zone_key_test)(void *zone); /* tests: a zone's portable key without world identities */
