/* Pilot slots, part: the wrapped calls' state (C in both builds: the tests read the refusal and the counters
 * and replace the switch's enter / leave and the stack walk by name). X4's calls through C_k's vtable copy,
 * a call from another slot's scope, the refusal's text and the authority test: update.h (C twin, C build
 * only; Rust: wrapped_calls.rs). */

/* ---- Refusals ---- */

/* The first refused entry of a session into a slot's scope, for the stop's row (slot_refusal=): tick, slot,
 * the scope that was open, frame thread or not, the thread, the why and the first callers in the image. */
typedef struct {
    uint64_t tick;
    unsigned slot, scope, frame;
    unsigned long thread;
    const char *why;
    unsigned frames;
    uint32_t rva[6];
} pslot_call_record;
static struct {
    pslot_call_record refused, skipped;
    volatile LONG64 skips;
} pslot_calls;
#define pslot_refusal pslot_calls.refused
#define pslot_present_first pslot_calls.skipped
#define pslot_present_skips pslot_calls.skips
static volatile LONG64 pslot_refusals, pslot_switches, pslot_switch_back_fails;
static USHORT (*pslot_capture_test)(ULONG, ULONG, void **, PULONG); /* tests: the stack walk */

/* ---- A call from another slot's scope ---- */

/* X4 calls into slot k's controller from inside slot j's scope (a highway controller over a slot ship hands
 * its calls on). On the frame thread slot j's scope is left, slot k's entered, the call made, and slot j's
 * entered again (slot_switches=). Off the frame thread, or where a scope cannot change, the call is refused
 * as before. */
static int pslot_switch_on = 1; /* 0: such calls refused (tests) */
static int (*pslot_switch_enter)(unsigned) = pslot_enter; /* tests */
static int (*pslot_switch_leave)(unsigned) = pslot_leave;

/* ---- The docking's questions and a contact of the ship (status dockq= and contact=) ---- */

static volatile LONG64 pslot_dockq_scoped, pslot_dockq_plain;
static volatile LONG64 pslot_contact_scoped, pslot_contact_plain;
