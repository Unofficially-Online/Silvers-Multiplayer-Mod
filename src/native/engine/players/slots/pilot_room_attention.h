/* Pilot room attention: the room a player 2..N sits or walks in gets the attention X4 gives its own player's.
 * X4 keeps its own player's room "in room", so the player and its ship computer keep their attention through
 * zone changes; players 2..N's rooms followed the zone, and their autopilot scripts stopped unheard.
 * Hooks the room classes' attention slot and recomputes a seated player's room once (simulation state only).
 * Turn on: native_gate_pilot_slots_room_attention (on in every session); installed with the slots' hooks.
 * History: docs/native/history/pilot_room_attention.md */

/* Entry points (callers in players/slots/pilot_slots.h unless named).
 *   prat_arm_check(base, &rva)   pilot_room_attention_lua gate.pilot_slots_room_attention(1): arming
 *                                (UI thread)
 *   prat_install(), prat_restore(), prat_intact(), prat_reset()   with the slots' hooks: seat, stop, tick
 * check
 *   prat_pass()                  pslot_pass: frame thread, live window, no scope open
 *   prat_status(out, size, n)    the pilot slots row: rat= and rat_why=
 *   prat_room_attention(room)    called by X4: slot 703 of the three room classes (any thread computing
 * attention)
 *   prat_on                      also pilot_join_modules.h (module bit 128) */

/* Switches.
 *   native_gate_pilot_slots_room_attention   on in every session */

/* ---- X4 code: the room compute, SetAttention, the room vtables ---- */

#define PRAT_ROOM_COMPUTE 0x76e520u /* U::Room::vfunc703: a room's attention */
#define PRAT_ROOM_COMPUTE_SIZE 0x180u
#define PRAT_ROOM_COMPUTE_SHA "61ccd72154b8d25d246bb3832ae056b500c6c40ed942ed9e44db05b8841df146"
/* SetAttention(component, level): level 1 recomputes (slot 703) when +0xd1 is set */
#define PRAT_SET_ATTENTION 0x3d5660u
/* its first chunk, as view_points.h pins it (the join swaps its two posts) */
#define PRAT_SET_ATTENTION_SIZE 0x64u
#define PRAT_SET_ATTENTION_SHA "8e948a0788bbacca91415cb51e228e73bc416c608d2398b07f05312fb19b56eb"
#define PRAT_SLOT 703u
#define PRAT_INROOM 11
#define PRAT_ATTENTION 0x1ecu /* Component: its attention level */
#define PRAT_LIVE 0xd1u /* Component: X4 recomputes its attention (3d5671) */
#define PRAT_PARENT 0x70u
#define PRAT_DEPTH 32u
typedef int32_t (*prat_compute_fn)(void *room);
/* determinism/attention/view_points/view_points.h: [rva, rva+size) at base with its own patched sites read as
 * X4's; 0 a site holds anything else. */
static int view_as_original(const unsigned char *base, unsigned rva, unsigned size, unsigned char *copy);
typedef void (*prat_set_fn)(void *component, int level);
/* U::Room, U::Cockpit, U::ControlRoom: every room class whose slot 703 is 0x76e520 and whose notifier is the
 * room's (U::DockingBay shares the compute, not the notifier, and holds no player). */
static const uint32_t prat_vtables[] = {0x2b26a78u, 0x2aa0628u, 0x2a8adf8u};
#define PRAT_VTABLES (sizeof(prat_vtables) / sizeof(*prat_vtables))

/* ---- State ---- */

static int prat_on; /* native_gate_pilot_slots_room_attention */
static int prat_installed;
static const char *prat_why = "-";
static unsigned prat_failed_rva;
static prat_compute_fn prat_compute_override; /* tests: in place of X4's compute */
static prat_set_fn prat_set_override; /* tests: in place of X4's SetAttention */
static volatile LONG64 prat_asked, prat_raised, prat_recomputed;

/* ---- Entries and a player's room ---- */

static void **prat_entry(unsigned i) {
    return (void **)(X4B(pnat_base, prat_vtables[i]) + 8u * PRAT_SLOT);
}
/* The seated slot 2..N whose player has this room among its ancestors, 0 none. */
static unsigned prat_holder(const unsigned char *room) {
    if (!room) {
        return 0;
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        const pslot_slot *s = &pslots[k];
        unsigned char *at = NULL;
        if (!s->player || !s->seated || !pilot_slot_someone(k, stats.issued) ||
            !read_local(s->player + PRAT_PARENT, &at, 8)) {
            continue; /* nobody at the slot (native_gate_view_present): its room is like any other */
        }
        for (unsigned depth = 0; at && depth < PRAT_DEPTH; depth++) {
            if (at == room) {
                return k;
            }
            if (!read_local(at + PRAT_PARENT, &at, 8)) {
                break;
            }
        }
    }
    return 0;
}

/* ---- The hook ---- */

/* Slot 703 of the room classes: X4's answer, or inroom for a room a slot's player is in. */
static int32_t prat_room_attention(void *room) {
    prat_compute_fn original = prat_compute_override;
    if (!original) {
        original = (prat_compute_fn)(void *)(X4B(pnat_base, PRAT_ROOM_COMPUTE));
    }
    const int32_t level = original(room);
    InterlockedIncrement64(&prat_asked);
    if (level < PRAT_INROOM && prat_holder((const unsigned char *)room)) {
        InterlockedIncrement64(&prat_raised);
        return PRAT_INROOM;
    }
    return level;
}

/* ---- The pass ---- */

/* 1 when this component is one of the hooked room classes (by its vtable). */
static int prat_is_room(const unsigned char *component) {
    uintptr_t vtable = 0;
    if (!component || !read_local(component, &vtable, 8)) {
        return 0;
    }
    for (unsigned i = 0; i < PRAT_VTABLES; i++) {
        if (vtable == (uintptr_t)(X4B(pnat_base, prat_vtables[i]))) {
            return 1;
        }
    }
    return 0;
}
/* The pass (pslot_pass, live window, frame thread, no scope open): each seated slot's room below inroom is
 * recomputed by X4, once it answers inroom it is left alone. */
static void prat_pass(void) {
    if (!prat_installed) {
        return;
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        const pslot_slot *s = &pslots[k];
        unsigned char *room = NULL;
        int32_t level = PRAT_INROOM;
        unsigned char live = 0;
        if (!s->player || !s->seated || !pilot_slot_someone(k, stats.issued) ||
            !read_local(s->player + PRAT_PARENT, &room, 8) || !prat_is_room(room) ||
            !read_local(room + PRAT_ATTENTION, &level, 4) || level >= PRAT_INROOM ||
            !read_local(room + PRAT_LIVE, &live, 1) || !live) {
            continue;
        }
        prat_set_fn set = prat_set_override;
        if (!set) {
            set = (prat_set_fn)(void *)(X4B(pnat_base, PRAT_SET_ATTENTION));
        }
        set(room, 1);
        InterlockedIncrement64(&prat_recomputed);
    }
}

/* ---- Pins, install, restore ---- */

/* The compute's and SetAttention's bytes, and the three entries (X4's, or this hook). 1 fine; 0 with the
 * failed RVA. */
static int prat_pins_at(const unsigned char *base, unsigned *failed_rva) {
    static unsigned char copy[PRAT_ROOM_COMPUTE_SIZE];
    *failed_rva = 0;
    if (!base || !view_as_original(base, PRAT_ROOM_COMPUTE, PRAT_ROOM_COMPUTE_SIZE, copy) ||
        !hash_ok(copy, PRAT_ROOM_COMPUTE_SIZE, PRAT_ROOM_COMPUTE_SHA)) {
        *failed_rva = PRAT_ROOM_COMPUTE;
        return 0;
    }
    if (!view_as_original(base, PRAT_SET_ATTENTION, PRAT_SET_ATTENTION_SIZE, copy) ||
        !hash_ok(copy, PRAT_SET_ATTENTION_SIZE, PRAT_SET_ATTENTION_SHA)) {
        *failed_rva = PRAT_SET_ATTENTION;
        return 0;
    }
    for (unsigned i = 0; i < PRAT_VTABLES; i++) {
        void *entry = NULL;
        const uint32_t at = prat_vtables[i] + 8u * PRAT_SLOT;
        if (!read_local(X4B(base, prat_vtables[i]) + 8u * PRAT_SLOT, &entry, 8) ||
            (entry != (void *)(X4B(base, PRAT_ROOM_COMPUTE)) && entry != (void *)prat_room_attention)) {
            *failed_rva = at;
            return 0;
        }
    }
    return 1;
}
/* gate.pilot_slots_room_attention(1) (pilot_room_attention_lua.h): the pins on the live image at the option's
 * arming. */
static int prat_arm_check(const unsigned char *base, unsigned *failed_rva) {
    const int ok = prat_pins_at(base, failed_rva);
    if (!ok) {
        pin_failed_rva = *failed_rva;
    }
    return ok;
}
static int prat_entry_back(unsigned i) {
    return *(void *volatile *)prat_entry(i) == X4B(pnat_base, PRAT_ROOM_COMPUTE) ||
           pnat_swap8(prat_entry(i), (void *)prat_room_attention, X4B(pnat_base, PRAT_ROOM_COMPUTE), 1);
}
/* At the seat, with the slots' hooks (pslot_hook_install): all three entries or none. */
static void prat_install(void) {
    if (prat_installed) {
        return;
    }
    if (!prat_on) {
        prat_why = "off";
        return;
    }
    if (!prat_pins_at(pnat_base, &prat_failed_rva)) {
        prat_why = "pins";
        return;
    }
    for (unsigned i = 0; i < PRAT_VTABLES; i++) {
        if (!pnat_swap8(prat_entry(i), X4B(pnat_base, PRAT_ROOM_COMPUTE), (void *)prat_room_attention, 1)) {
            while (i--) {
                (void)prat_entry_back(i);
            }
            prat_why = "entry";
            return;
        }
    }
    prat_installed = 1;
    prat_why = "-";
}
static int prat_restore(void) {
    if (!prat_installed) {
        return 1;
    }
    int back = 1;
    for (unsigned i = PRAT_VTABLES; i--;) {
        back &= prat_entry_back(i);
    }
    if (back) {
        prat_installed = 0;
    }
    return !prat_installed;
}
static int prat_intact(void) {
    if (!prat_installed) {
        return 1;
    }
    for (unsigned i = 0; i < PRAT_VTABLES; i++) {
        if (*(void *volatile *)prat_entry(i) != (void *)prat_room_attention) {
            return 0;
        }
    }
    return 1;
}
static void prat_reset(void) {
    prat_asked = 0;
    prat_raised = 0;
    prat_recomputed = 0;
}

/* ---- Status ---- */

/* The status's part, after n bytes of it: the new length, 0 when it does not fit; nothing while the option is
 * off. */
static int prat_status(char *out, size_t capacity, int n) {
    char why[32];
    if (n <= 0 || (size_t)n >= capacity) {
        return 0;
    }
    if (!prat_on && !prat_installed) {
        return n;
    }
    if (!strcmp(prat_why, "pins")) {
        snprintf(why, sizeof(why), "pins:%x", prat_failed_rva);
    } else {
        snprintf(why, sizeof(why), "%s", prat_why);
    }
    const int more =
            snprintf(out + n, capacity - (size_t)n, " rat=%d:%lld/%lld/%lld rat_why=%s", prat_installed,
                     (long long)prat_asked, (long long)prat_raised, (long long)prat_recomputed, why);
    if (more < 0 || (size_t)(n + more) >= capacity) {
        return 0;
    }
    return n + more;
}
