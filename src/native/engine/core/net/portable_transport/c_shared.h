/* Portable transport, part: gate and test state, locks and callbacks. */

static unsigned portable_wire_enabled, portable_wire_draining, portable_wire_closed;
static unsigned portable_wire_finish_started;
static unsigned portable_wire_startup_ms = 600000;
static uint64_t portable_wire_epoch;
static SRWLOCK portable_wire_lock = SRWLOCK_INIT;
static SRWLOCK portable_wire_restore_lock = SRWLOCK_INIT;
static volatile LONG portable_wire_restore_complete;
static char portable_wire_agent[65];
static const char *portable_wire_stage = "off";
static unsigned portable_wire_terminal_restored;
static void finish(unsigned reason);
static void close_connection(void);
static int closed_window(void);
static void gate_original_once(tick_fn original, void *frame, unsigned char loading);
