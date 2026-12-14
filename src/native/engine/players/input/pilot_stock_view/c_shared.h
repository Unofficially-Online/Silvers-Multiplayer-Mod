/* Pilot stock view, part: its state (C in both builds; the Rust part reaches it through its imports). The
 * neighbours and the tests read and write most of it by name: pilot_native sets X4's functions, the tests
 * free the page and clear the flag and the views, pilot_join copies the views and soft targets at a join,
 * pilot_slots sets the capturing slot's player and pilot_present its selected target. In the C build's order
 * of definition. */

static pview_fns pview_fn;

static unsigned char *pview_page; /* the trampolines, 0x40 bytes per site */
static int pview_installed;
/* Each slot's replayed view of one tick, for every thread: bit 63 valid, 34..62 the tick's low 29 bits,
 * 33 floating, 32 cockpit, 0..31 the FOV factor's bits. */
static volatile LONG64 pview_state[PILOT_SLOTS];
static uint64_t pview_target_replay[PILOT_SLOTS], pview_target_tick[PILOT_SLOTS];
static volatile LONG64 pview_calls[PVIEW_SITES], pview_neutral, pview_samples, pview_unportable;
/* Calls per phase: 0 the frame thread simulating, 1 the main thread, 2 any other thread, 3 the frame thread
 * rendering. Phases 0..2 must be equal on every client; only rendering follows the camera. */
static volatile LONG64 pview_thread_calls[4][PVIEW_SITES];

/* The capturing slot's player when it is not X4's own (client k seated as its slot's player). */
static unsigned char *pview_slot_player;
static uint64_t pview_slot_target; /* the target this client selected for its slot (pilot_present) */
