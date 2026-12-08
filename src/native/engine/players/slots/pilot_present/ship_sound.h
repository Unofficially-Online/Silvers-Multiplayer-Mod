/* Pilot present, part: the own ship's sound set on client k, and the tick check of stop 223. */

/* ---- The own ship's sound set (native_gate_ship_sound_context) ---- */

/* X4 starts a ship's own sounds (cockpit ambience, the ship's detail group) when the player's camera enters
 * it, and that test follows view point 1 on every client. On client k each pass finds the ship slot k's
 * player is in and, when it changed, calls the stop slot on the one it left and the start slot on the new
 * one, with X4's own arguments. Only the two sound slots run, never the camera events (their attention part
 * is simulation). A station is no ship: it gets neither call. A fault ends the module (context_fault). */
#define PSCTX_ENTERED 0x7cddc0u
#define PSCTX_ENTERED_SIZE 0xa3u
#define PSCTX_ENTERED_SHA "9a6e057e4e9e142a9c7e53088cb51e5a1cef3167c58eb635e0eca6fa668a04d0"
#define PSCTX_LEFT 0x7cde70u
#define PSCTX_LEFT_SIZE 0x99u
#define PSCTX_LEFT_SHA "60e8389ac294f5f34dc5a21b8c5f18b59795b176df1b0979990190a1b9af8467"
#define PSCTX_STOP_FN 0x7c8c60u
#define PSCTX_STOP_FN_SIZE 0x10u
#define PSCTX_STOP_FN_SHA "a94800dfec37fb51e9229a17db7f7a92a918bb05ea3357a5340564283f8afbab"
#define PSCTX_START_SLOT 0x23b8u /* Ship slot 1143 */
#define PSCTX_STOP_SLOT 0x23c0u /* Ship slot 1144 */
#define PSCTX_KIND 0x395d024u /* the list's one entry (read live: set at X4's start) */
#define PSCTX_NAME 0x2f61360u /* the name argument */
#define PSCTX_DEPTH 8u
/* X4's small list of 32-bit entries (0xce7c0's layout): four inline, capacity 4 at +0x10, count at +0x18. */
typedef struct {
    uint32_t inline_[4];
    uint64_t capacity, count;
} psctx_list;
typedef void (*psctx_start_fn)(void *, psctx_list *, void *, unsigned char);
typedef void (*psctx_stop_fn)(void *, psctx_list *);
static int psctx, psctx_installed;
static uint64_t psctx_ship_id;
static volatile LONG64 psctx_starts, psctx_stops, psctx_faults;
static const char *psctx_why = "-";
static void *(*psctx_find)(uint64_t); /* tests; NULL: X4's registry (0xced70) */
static int psctx_pins(void) {
    if (!hash_ok(X4P(PSCTX_ENTERED), PSCTX_ENTERED_SIZE, PSCTX_ENTERED_SHA) ||
        !hash_ok(X4P(PSCTX_LEFT), PSCTX_LEFT_SIZE, PSCTX_LEFT_SHA) ||
        !hash_ok(X4P(PSCTX_STOP_FN), PSCTX_STOP_FN_SIZE, PSCTX_STOP_FN_SHA) || !ss_pins()) {
        return 0; /* ss_pins: the start and its seven slots */
    }
    for (unsigned i = 0; i < SS_VTABLES; i++) {
        void *stop = NULL;
        if (!read_local(X4P(ss_vtables[i]) + PSCTX_STOP_SLOT, &stop, 8) ||
            stop != (void *)(X4P(PSCTX_STOP_FN))) {
            return 0;
        }
    }
    return 1;
}
/* A component of a ship class: its vtable one of the seven whose slots 1143/1144 are the sound functions. */
static int psctx_is_ship(const unsigned char *p) {
    const unsigned char *vtable = NULL;
    if (!p || !read_local(p, &vtable, 8) || !vtable) {
        return 0;
    }
    for (unsigned i = 0; i < SS_VTABLES; i++) {
        if (vtable == X4B(pnat_base, ss_vtables[i])) {
            return 1;
        }
    }
    return 0;
}
/* The ship a component lies in, itself included; NULL when none (a room of a station). */
static unsigned char *psctx_ship_of(unsigned char *p) {
    for (unsigned depth = 0; p && depth < PSCTX_DEPTH; depth++) {
        if (psctx_is_ship(p)) {
            return p;
        }
        if (!read_local(p + 0x70, &p, 8)) {
            return NULL;
        }
    }
    return NULL;
}
static void *psctx_lookup(uint64_t id) {
    void *map = NULL;
    if (psctx_find) {
        return psctx_find(id);
    }
    return id && read_local(X4B(pnat_base, 0x6cf1500), &map, 8) && map
                   ? ((void *(*)(void *, uint64_t, int))(X4B(pnat_base, 0xced70)))(map, id, 4)
                   : NULL;
}
/* Slot 1143 or 1144 of a ship, as its camera handler calls it; no call on anything else (another class has
 * other functions there, or none). 0 on a fault (the module ends). */
static int psctx_call(unsigned char *ship, int start) {
    psctx_list list;
    void **vtable = NULL;
    void *fn = NULL;
    uint32_t kind = 0;
    memset(&list, 0, sizeof(list));
    list.capacity = 4;
    list.count = 1;
    if (!psctx_is_ship(ship)) {
        return 1;
    }
    if (!read_local(X4B(pnat_base, PSCTX_KIND), &kind, 4) || !read_local(ship, &vtable, 8) || !vtable ||
        !read_local((unsigned char *)vtable + (start ? PSCTX_START_SLOT : PSCTX_STOP_SLOT), &fn, 8) || !fn) {
        return 1;
    }
    list.inline_[0] = kind;
    uint64_t word = 0, *volatile rng = pres_rng_hold(&word);
    volatile int fault = 0;
    __try {
        if (start) {
            ((psctx_start_fn)fn)(ship, &list, X4B(pnat_base, PSCTX_NAME), 1);
        } else {
            ((psctx_stop_fn)fn)(ship, &list);
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    pres_rng_back(rng, word);
    if (fault) {
        InterlockedIncrement64(&psctx_faults);
        psctx_installed = 0;
        psctx_why = "context_fault";
        return 0;
    }
    InterlockedIncrement64(start ? &psctx_starts : &psctx_stops);
    return 1;
}
/* The pass: the ship slot k's player is in now, against the one it was in. */
static void psctx_follow(const pslot_slot *s) {
    if (!psctx_installed) {
        return;
    }
    unsigned char *ship = s->seated && s->player ? psctx_ship_of(pslot_at(s)) : NULL;
    uint64_t id = 0;
    if (ship && (!read_local(ship + 8, &id, 8) || !id)) {
        ship = NULL;
    }
    if (id == psctx_ship_id) {
        return;
    }
    if (psctx_ship_id) {
        unsigned char *left = psctx_lookup(psctx_ship_id);
        if (left && !psctx_call(left, 0)) {
            return;
        }
    }
    psctx_ship_id = 0;
    if (ship && psctx_call(ship, 1)) {
        psctx_ship_id = id;
    }
}
static void psctx_end(void) {
    if (psctx_installed && psctx_ship_id) {
        unsigned char *left = psctx_lookup(psctx_ship_id);
        if (left) {
            (void)psctx_call(left, 0);
        }
    }
    psctx_ship_id = 0;
    psctx_installed = 0;
}

/* ---- The tick check (stop 223) ---- */

/* The tick check of stop 223: the play site still ours, the own ship's sound set not ended by a fault. */
static const char *psctx_check_why = "-";
static int psctx_armed_any(void) {
    return pres_play_installed || psctx || pres_play;
}
static int psctx_check(void) {
    const char *why = !pres_play_intact() ? "play_site_lost" : strcmp(psctx_why, "-") ? psctx_why : NULL;
    if (!why) {
        return 1;
    }
    if (!strcmp(psctx_check_why, "-")) {
        psctx_check_why = why;
    }
    return 0;
}
