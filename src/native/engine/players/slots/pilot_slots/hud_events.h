/* Pilot slots, part: X4's flight control events reach this client's HUD for its own slot, not for slot 1. */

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
static int phud_is_ui(unsigned which, void *listener) {
    void *vtable = NULL;
    return listener && pnat_base && read_local(listener, &vtable, 8) &&
           vtable == (void *)(X4B(pnat_base, (which ? PHUD_STARTED_UI : PHUD_STOPPED_UI)));
}
static void phud_call(unsigned which, void *listener, double now) {
    int fault = 0;
    __try {
        (*(phud_handler_fn **)listener)[which ? PHUD_STARTED_HANDLER : PHUD_STOPPED_HANDLER](listener, NULL,
                                                                                             now, NULL);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    InterlockedIncrement64(fault ? &phud_faults : &phud_delivered);
    phud_recent[phud_recent_n % PHUD_RECENT].which = which;
    phud_recent[phud_recent_n % PHUD_RECENT].tick = stats.issued;
    ++phud_recent_n;
}
static void phud_dispatch(unsigned which, void *event, void *listener, void *source, double time) {
    if (pstk_capture_slot >= 2 && phud_is_ui(which, listener)) {
        unsigned i = 0, known = 0;
        uint64_t id = 0;
        for (; i < PHUD_LISTENERS; i++) {
            if (phud_listeners[which][i] == listener) {
                known = 1;
                break;
            }
        }
        for (i = 0; !known && i < PHUD_LISTENERS; i++) {
            if (!phud_listeners[which][i]) {
                phud_listeners[which][i] = listener;
                InterlockedIncrement64(&phud_seen);
                if (phud_state == (int)which) {
                    phud_call(which, listener, time); /* noted late: the state its slot is in */
                }
                break;
            }
        }
        /* the source as X4 hands it on: the canonical player, by object or by ID */
        if (pslot_p1 && (source == (void *)pslot_p1 ||
                         (read_local(pslot_p1 + 8, &id, 8) && id && source == (void *)(uintptr_t)id))) {
            InterlockedIncrement64(&phud_kept);
            return;
        }
    }
    phud_original[which](event, listener, source, time);
}
static void phud_started(void *event, void *listener, void *source, double time) {
    phud_dispatch(1, event, listener, source, time);
}
static void phud_stopped(void *event, void *listener, void *source, double time) {
    phud_dispatch(0, event, listener, source, time);
}
/* The noted listeners of one class get their own typed handler called. */
static void phud_deliver(unsigned which, double now) {
    if (!phud_installed) {
        return;
    }
    for (unsigned i = 0; i < PHUD_LISTENERS; i++) {
        void *listener = phud_listeners[which][i];
        if (!listener) {
            continue;
        }
        if (!phud_is_ui(which, listener)) {
            phud_listeners[which][i] = NULL;
            continue;
        } /* gone (a UI reload) */
        phud_call(which, listener, now);
    }
}
/* This client's own slot's replayed SPACE edge (pilot_stock): its HUD's listeners of that class. */
static void phud_edge(unsigned slot, unsigned char active, double now) {
    if (slot < 2 || slot != pstk_capture_slot) {
        return;
    }
    const unsigned which = active ? 1u : 0u;
    phud_state = (int)which;
    phud_deliver(which, now);
}
static int phud_install(void) {
    if (phud_installed) {
        return 1;
    }
    if (!pnat_base || !hash_ok(X4B(pnat_base, PHUD_STARTED_DISPATCH), PHUD_DISPATCH_SIZE, PHUD_STARTED_SHA) ||
        !hash_ok(X4B(pnat_base, PHUD_STOPPED_DISPATCH), PHUD_DISPATCH_SIZE, PHUD_STOPPED_SHA)) {
        return 0;
    }
    phud_original[1] = (phud_dispatch_fn)(X4B(pnat_base, PHUD_STARTED_DISPATCH));
    phud_original[0] = (phud_dispatch_fn)(X4B(pnat_base, PHUD_STOPPED_DISPATCH));
    memset(phud_listeners, 0, sizeof(phud_listeners));
    phud_state = -1;
    if (!pnat_swap8(X4B(pnat_base, PHUD_STARTED_EVENT) + PHUD_DISPATCH_SLOT, (void *)phud_original[1],
                    (void *)phud_started, 1)) {
        return 0;
    }
    if (!pnat_swap8(X4B(pnat_base, PHUD_STOPPED_EVENT) + PHUD_DISPATCH_SLOT, (void *)phud_original[0],
                    (void *)phud_stopped, 1)) {
        (void)pnat_swap8(X4B(pnat_base, PHUD_STARTED_EVENT) + PHUD_DISPATCH_SLOT, (void *)phud_started,
                         (void *)phud_original[1], 1);
        return 0;
    }
    phud_installed = 1;
    return 1;
}
static int phud_uninstall(void) {
    if (!phud_installed) {
        return 1;
    }
    if (!pnat_swap8(X4B(pnat_base, PHUD_STARTED_EVENT) + PHUD_DISPATCH_SLOT, (void *)phud_started,
                    (void *)phud_original[1], 1) ||
        !pnat_swap8(X4B(pnat_base, PHUD_STOPPED_EVENT) + PHUD_DISPATCH_SLOT, (void *)phud_stopped,
                    (void *)phud_original[0], 1)) {
        return 0;
    }
    phud_installed = 0;
    memset(phud_listeners, 0, sizeof(phud_listeners));
    return 1;
}
