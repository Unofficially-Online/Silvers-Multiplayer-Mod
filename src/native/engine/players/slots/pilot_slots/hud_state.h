/* Pilot slots, part: the HUD events' and the controller end's state, C in both builds (the status row, the
 * hooks, head_own and the tests read the sites' numbers, the listeners, the originals, the stub's places and
 * the counters by name). The events: hud_events.h; the controller end: controller_end.h. */

/* ---- The HUD's flight control events ---- */

/* The stock crosshair script shows its reticle and bars on flightControlStarted and takes them down on
 * flightControlStopped, from two UI listeners registered on slot 1's player: every client's crosshair
 * followed slot 1. Both events' dispatch (vtable slot +0x10) is re-pointed. On a client of slot 2..N the UI
 * listeners are noted, slot 1's events do not reach them, and this client's own slot's replayed SPACE edge
 * calls their handlers. Every other listener passes. Client local, UI only; pinned, else not installed
 * (status hud=). */
#define PHUD_STARTED_EVENT 0x2ba90b0u /* U::FlightControlStartedEvent's vtable */
#define PHUD_STOPPED_EVENT 0x2ba9078u /* U::FlightControlStoppedEvent's vtable */
#define PHUD_DISPATCH_SLOT 0x10u
#define PHUD_STARTED_DISPATCH 0x9b7060u
#define PHUD_STOPPED_DISPATCH 0x9b7100u
#define PHUD_DISPATCH_SIZE 0x93u
#define PHUD_STARTED_SHA "28eb0431bd5be16d4c08b70ee9d8b0d6484d8bb433b17ef032fb786bed9b0a46"
#define PHUD_STOPPED_SHA "d13fa4a845e90b9a71f69f01f04da6652ea911eaa29b58f1f34eb7195d4f8a3d"
#define PHUD_STARTED_UI 0x2bd1b10u /* XAnark::AnarkFlightControlStartedEventInterface's vtable */
#define PHUD_STOPPED_UI 0x2bd0950u /* XAnark::AnarkFlightControlStoppedEventInterface's vtable */
#define PHUD_STARTED_HANDLER (0xa50u / 8u)
#define PHUD_STOPPED_HANDLER (0xa58u / 8u)
#define PHUD_LISTENERS 8u
typedef void (*phud_dispatch_fn)(void *event, void *listener, void *source, double time);
typedef void (*phud_handler_fn)(void *listener, void *source, double time, void *ship);
static int phud_installed, phud_state = -1; /* the own slot's last replayed edge: 0 off, 1 on, -1 none yet */
static void *phud_listeners[2][PHUD_LISTENERS]; /* [0] stopped, [1] started */
static volatile LONG64 phud_seen, phud_kept, phud_delivered, phud_faults;
static phud_dispatch_fn phud_original[2]; /* the two dispatch functions (tests set their own) */
/* The last PHUD_RECENT deliveries (status hud_last=, newest first: started 1 or stopped 0 @ tick). */
#define PHUD_RECENT 4u
static struct {
    unsigned which;
    uint64_t tick;
} phud_recent[PHUD_RECENT];
static unsigned phud_recent_n;

/* ---- A slot's ship docks ---- */

/* A docking ship gets its docking controller and X4 deletes the old one: for a slot's ship C_k, in the middle
 * of the simulation and outside every scope, so the destructor's player side would hit slot 1's. The
 * destructor's entry is hooked: for a seated slot's controller it runs in that slot's scope, and the seat
 * becomes 'docked' (no controller), which the next pass confirms. Every other controller passes. Pinned, else
 * not installed (status ctl_end=installed/scoped/plain/inside). */
#define PSLOT_CTL_END 0xd84730u
#define PSLOT_CTL_END_SIZE 0x4e7u
#define PSLOT_CTL_END_SHA "41bbe8ba92a63d834f7a6c11f485e5ca94ef333cbd238c012b879f4073651e50"
#define PSLOT_CTL_END_STUB 0x900u /* on the slots' near page, well after the others (they end at 0x480) */
#define PSLOT_CTL_END_TRAMPOLINE 0x920u /* the destructor's first instruction, then on at +5 */
static const unsigned char pslot_ctl_end_head[5] = {0x48, 0x89, 0x5c, 0x24, 0x10}; /* mov [rsp+0x10],rbx */
typedef void (*pslot_ctl_end_fn)(void *controller);
static int pslot_ctl_end_installed;
static unsigned char pslot_ctl_end_patched[5];
static volatile LONG64 pslot_ctl_ends_scoped, pslot_ctl_ends_plain, pslot_ctl_ends_inside;
static int pslot_own_release; /* our own release of a seat runs (a stand-up, a seat's end): not X4's doing */
static pslot_ctl_end_fn pslot_ctl_end_original; /* tests: in place of the trampoline */
/* The controller whose end X4 runs now, and its thread (presentation/render/head_own.h drops its head). */
static void *volatile pslot_ending;
static volatile DWORD pslot_ending_thread;
