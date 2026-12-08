/* Offer discovery: every player discovers mission offers in lockstep, at the same tick on every PC.
 * X4 discovers an offer when a menu lists it: that changes the player's offer memory and raises an MD event
 * on that client only. Menus now only ask; once a second the gate runs X4's own discovery for each player.
 * Turn on: native_gate_offer_discovery (on by default; needs native_gate_missions_per_player).
 * Limits: off in mixed Windows/Linux games (no Linux twin). Found only in its player's space and radius.
 * History: docs/native/history/offer_discovery.md */

/* How it works.
 * X4's offer routine is hooked at its entry. Outside the gate's pass it answers "listed" with X4's own checks
 * and changes nothing, so every client's menus list what X4 would. In the slots' pass X4's own routine runs
 * for every offer of slot k or of nobody, inside slot k's scope: the memory and the event are slot k's,
 * at the same tick on every client. A behaviour change: discovery no longer waits for a menu to ask. */

/* Entry points (Lua method in players/missions/lua/offer_discovery_lua.h; other callers named).
 *   ofd_install()          gate.mpp_discovery(1): the probe, after missions per player
 *   ofd_pass(tick)         players/slots/pilot_slots.h: the slots' pass, frame thread; acts once a second
 *   ofd_entry(entry)       called by X4: the hooked entry of the offer routine (offer lists, the map's list)
 *   ofd_restore()          players/missions/mission_owners.h mpp_restore_hook: at the session's end
 *   ofd_status(out, cap)   players/missions/mission_owners.h: the " discovery=" part of the MPP status row */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_offer_discovery       on by default; set off for mixed Windows/Linux games
 *   native_gate_missions_per_player   needed: the slots' scopes and the offers' owners are its
 *   No stop reason: a failed pin or patch leaves it off, and a lost entry stops the pass ("lost").
 *   Status: ofd_status, part of the MPP row; tools parse its keys. */

/* ---- X4 code we use (9.00): the routine, its two predicates, the memory add, the layouts ---- */

#define OFD_FN 0x114f180u              /* (offer entry) -> listed; changes the player's offer memory */
#define OFD_FN_SIZE 0x132u
#define OFD_FN_SHA "a6cb301e3c1dd47e84de7c38795189f1a13177f129ee1c26827623a11114fac9"
#define OFD_ANCESTOR 0x114f0f0u /* (entry): one of the offer's spaces is an ancestor of X4's player */
#define OFD_ANCESTOR_SIZE 0x5eu
#define OFD_ANCESTOR_SHA "e666373e7cb4fae278c5f2e46f3854210593dd6735cf51411e4aee46b0e8ef0c"
#define OFD_SEEN 0x114efd0u /* (entry): no place or radius, or X4's player within the radius in its sector */
#define OFD_SEEN_SIZE 0x11fu
#define OFD_SEEN_SHA "aa2a2bd787aa70bc7134854430e357d89ec942adcbfde1c759894961ae51826a"
#define OFD_ADD 0x72b060u /* (player, entry, 1): into the memory, PlayerDiscoveredMissionOfferEvent posted */
#define OFD_ADD_SIZE 0xe6u
#define OFD_ADD_SHA "75c9e33ce11733528de1fc70c1e00c0da49756de4ed28535f0d98876c342953d"
/* the universe record and its player (players/slots/virtual_players.h VPS_SINGLETON) */
#define OFD_UNIVERSE 0x3d198f8u
#define OFD_PLAYER 0x230u
#define OFD_MEMORY 0x890a0u /* the player's offer memory */
#define OFD_MEMORY_HAS 0x30u /* the memory's vtable slot: has(memory, offer ID) */
#define OFD_IS_CLASS 0x11e8u /* a component's vtable: IsClass(component, class) */
#define OFD_PLACE_CLASS 0x5fu
#define OFD_FLAG 0x2e0u /* the place's flag (the routine) and the entry's (the exports skip such entries) */
#define OFD_ENTRY_VALID 0x08u
#define OFD_ENTRY_PLACE 0x10u
#define OFD_HEAD 6u /* the entry's first two instructions, moved to the trampoline */
#define OFD_STUB 0x00u /* on the page: the jump to ofd_entry */
#define OFD_TRAMPOLINE 0x20u /* on the page: the entry's first instructions, then the jump back into X4 */
#define OFD_OFFERS_MAX 4096u
#define OFD_PERIOD 30u /* ticks between two passes (one second) */
#define OFD_PHASE 13u
typedef unsigned char (*ofd_fn)(void *entry);
typedef unsigned char (*ofd_has_fn)(void *memory, uint64_t id);
typedef unsigned char (*ofd_class_fn)(void *component, unsigned klass);
static const unsigned char ofd_head[OFD_HEAD] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x57};

/* ---- State ---- */

/* The hook: written at install and restore; the pass writes ofd_why "lost". */
static unsigned char *ofd_page;
static unsigned char ofd_patched[5];
static int ofd_installed;
static const char *ofd_why = "off";
/* The pass: frame thread. */
static int ofd_depth; /* > 0: the pass runs X4's own routine (on ofd_thread) */
static DWORD ofd_thread;
/* Counters of the status row: interlocked, any thread. */
static volatile LONG64 ofd_asked, ofd_own, ofd_passes, ofd_listed_count, ofd_refused;
/* Tests' stand-ins: in place of the trampoline and X4's two predicates. */
static ofd_fn ofd_original_test, ofd_ancestor_test, ofd_seen_test;
static int ofd_frame_test = -1; /* >= 0: pslot_frame_thread()'s answer */
static int (*ofd_scope_test)(unsigned k, int enter); /* in place of pslot_enter / pslot_leave */

/* ---- X4's routine, and its answer without changes ---- */

/* X4's own routine through the trampoline: it changes the memory and posts the event. */
static ofd_fn ofd_original(void) {
    return ofd_original_test ? ofd_original_test : (ofd_fn)(void *)(ofd_page + OFD_TRAMPOLINE);
}
/* X4's player as the routine reads it: the universe's player. */
static unsigned char *ofd_player(void) {
    unsigned char *universe = NULL, *player = NULL;
    if (!read_local(X4P(OFD_UNIVERSE), &universe, 8) || !universe ||
        !read_local(universe + OFD_PLAYER, &player, 8)) {
        return NULL;
    }
    return player;
}
/* The routine's answer without its changes: X4's checks in X4's order. */
static unsigned char ofd_listed(unsigned char *entry) {
    uint64_t valid = 0;
    unsigned char *place = NULL;
    if (!entry || !read_local(entry + OFD_ENTRY_VALID, &valid, 8) || !valid) {
        return 0;
    }
    if (read_local(entry + OFD_ENTRY_PLACE, &place, 8) && place) {
        unsigned char *vtable = NULL;
        ofd_class_fn is_class = NULL;
        unsigned char flag = 0;
        if (!read_local(place, &vtable, 8) || !vtable || !read_local(vtable + OFD_IS_CLASS, &is_class, 8) ||
            !is_class) {
            return 0;
        }
        if (is_class(place, OFD_PLACE_CLASS) && (!read_local(place + OFD_FLAG, &flag, 1) || !flag)) {
            return 0;
        }
    }
    if (!(ofd_ancestor_test ? ofd_ancestor_test : (ofd_fn)(void *)(X4P(OFD_ANCESTOR)))(entry)) {
        return 0;
    }
    unsigned char *player = ofd_player();
    if (player) {
        unsigned char *memory = player + OFD_MEMORY, *vtable = NULL;
        ofd_has_fn has = NULL;
        uint64_t id = 0;
        if (read_local(memory, &vtable, 8) && vtable && read_local(vtable + OFD_MEMORY_HAS, &has, 8) && has &&
            read_local(entry, &id, 8) && has(memory, id)) {
            return 1;
        }
    }
    return (ofd_seen_test ? ofd_seen_test : (ofd_fn)(void *)(X4P(OFD_SEEN)))(entry) ? 1 : 0;
}

/* ---- The hook ---- */

/* X4's own routine inside the gate's pass, on its thread; the answer without changes everywhere else. */
static unsigned char ofd_dispatch(unsigned char *entry) {
    if (ofd_depth > 0 && GetCurrentThreadId() == ofd_thread) {
        InterlockedIncrement64(&ofd_own);
        return ofd_original()(entry);
    }
    InterlockedIncrement64(&ofd_asked);
    return ofd_listed(entry);
}
/* The stub's jump lands here: one fixed address for X4's callers. */
__attribute__((noinline)) static unsigned char ofd_entry(void *entry) {
    return ofd_dispatch((unsigned char *)entry);
}

/* ---- The pass ---- */

/* Whose offer this is (lua_mpp_owner's rule, mission_owners/mission_owners_lua.h): the slot of its cue or
 * nearest claimed ancestor, 0 nobody's. Tests may answer in its place. */
static unsigned (*ofd_owner_test)(uint64_t id);
static unsigned ofd_owner(const unsigned char *entry) {
    uint64_t id = 0;
    if (!read_local(entry, &id, 8) || !id) {
        return 0;
    }
    if (ofd_owner_test) {
        return ofd_owner_test(id);
    }
    return mpp_count || mpp_first_count ? mpp_slot_of(uimis_cue(id)) : 0u;
}
/* X4's own routine for every offer the list exports would ask about that is slot k's or nobody's, for X4's
 * player of now (slot k's); 1 when the manager's list could be read. */
static int ofd_discover_all(unsigned char *m, unsigned k) {
    unsigned char *begin = NULL, *end = NULL;
    if (!m || !read_local(m + UIMIS_OFFERS, &begin, 8) || !read_local(m + UIMIS_OFFERS + 8, &end, 8) ||
        !begin || end < begin) {
        return 0;
    }
    const size_t n = (size_t)(end - begin) / UIMIS_OFFER_SIZE;
    if (n > OFD_OFFERS_MAX) {
        return 0;
    }
    ofd_thread = GetCurrentThreadId();
    ++ofd_depth;
    for (size_t i = 0; i < n; i++) {
        unsigned char *entry = begin + i * UIMIS_OFFER_SIZE, flag = 0;
        if (!read_local(entry + OFD_FLAG, &flag, 1) || flag) {
            continue; /* the list exports skip such an entry */
        }
        const unsigned owner = ofd_owner(entry);
        if (owner && owner != k) {
            continue;
        }
        if (ofd_entry(entry)) {
            InterlockedIncrement64(&ofd_listed_count);
        }
    }
    --ofd_depth;
    return 1;
}
static int ofd_intact(void);
/* The slots' pass at its phase, no scope open: slot 1 as X4's own player, slot k inside its scope.
 * An entry somebody else rewrote stops the pass ("lost"): the menus would change the memory again. */
static void ofd_pass(uint64_t tick) {
    unsigned char *m;
    if (!ofd_installed || !mpp_armed || tick % OFD_PERIOD != OFD_PHASE || pstk_scope_slot ||
        mpp_active_open || pres_open || mpp_a1_open ||
        !(ofd_frame_test >= 0 ? ofd_frame_test : pslot_frame_thread()) ||
        !(m = uimis_manager(UIMIS_MISSION_MANAGER))) {
        return;
    }
    if (!ofd_intact()) {
        ofd_why = "lost";
        return;
    }
    for (unsigned k = 1; k <= PILOT_SLOTS; k++) {
        if (k >= 2 && !pslots[k].player) {
            continue;
        }
        if (k >= 2 && !(ofd_scope_test ? ofd_scope_test(k, 1) : pslot_enter(k))) {
            InterlockedIncrement64(&ofd_refused);
            continue;
        }
        if (ofd_discover_all(m, k)) {
            InterlockedIncrement64(&ofd_passes);
        }
        if (k >= 2) {
            if (ofd_scope_test) {
                ofd_scope_test(k, 0);
            } else {
                pslot_leave(k);
            }
        }
    }
}

/* ---- Install and restore ---- */

/* X4's code as pinned, and the entry's head as the trampoline copies it. */
static int ofd_pins(void) {
    return image && hash_ok(X4P(OFD_FN), OFD_FN_SIZE, OFD_FN_SHA) &&
           !memcmp(X4P(OFD_FN), ofd_head, OFD_HEAD) &&
           hash_ok(X4P(OFD_ANCESTOR), OFD_ANCESTOR_SIZE, OFD_ANCESTOR_SHA) &&
           hash_ok(X4P(OFD_SEEN), OFD_SEEN_SIZE, OFD_SEEN_SHA) &&
           hash_ok(X4P(OFD_ADD), OFD_ADD_SIZE, OFD_ADD_SHA);
}
/* A page within a 32-bit jump's reach of the routine, for the stub and the trampoline. */
static unsigned char *ofd_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(OFD_FN)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            intptr_t d = (intptr_t)p - (intptr_t)(X4P(OFD_FN));
            if (d > INT32_MIN / 2 && d < INT32_MAX / 2) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int view_cas_bytes(unsigned rva, const unsigned char *expected, const unsigned char *value,
                          unsigned n); /* determinism/attention/view_points/view_points.h */
/* An absolute jump to target at p: mov rax, target; jmp rax (12 bytes). */
static void ofd_abs_jump(unsigned char *p, const void *target) {
    p[0] = 0x48;
    p[1] = 0xb8;
    memcpy(p + 2, &target, 8);
    p[10] = 0xff;
    p[11] = 0xe0;
}
/* Points the routine's entry at the page; 1 when it is ours, else 0 and ofd_why. */
static int ofd_install(void) {
    if (ofd_installed) {
        return 1;
    }
    if (!ofd_pins()) {
        ofd_why = "pins";
        return 0;
    }
    if (!ofd_page && !(ofd_page = ofd_alloc_page())) {
        ofd_why = "page";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(ofd_page, 0x1000, PAGE_READWRITE, &old)) {
        ofd_why = "page";
        return 0;
    }
    memset(ofd_page, 0xcc, 0x1000);
    ofd_abs_jump(ofd_page + OFD_STUB, (const void *)ofd_entry);
    memcpy(ofd_page + OFD_TRAMPOLINE, ofd_head, OFD_HEAD);
    ofd_abs_jump(ofd_page + OFD_TRAMPOLINE + OFD_HEAD, X4P(OFD_FN) + OFD_HEAD);
    if (!VirtualProtect(ofd_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        ofd_why = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), ofd_page, 0x1000);
    const int32_t rel = (int32_t)((intptr_t)(ofd_page + OFD_STUB) - (intptr_t)(X4P(OFD_FN) + 5));
    ofd_patched[0] = 0xe9;
    memcpy(ofd_patched + 1, &rel, 4);
    ofd_asked = ofd_own = ofd_passes = ofd_listed_count = ofd_refused = 0;
    ofd_depth = 0;
    if (!view_cas_bytes(OFD_FN, ofd_head, ofd_patched, 5)) {
        ofd_why = "entry";
        return 0;
    }
    ofd_installed = 1;
    ofd_why = "-";
    return 1;
}
/* X4's entry back; ofd_why says "restore" when the bytes were not ours any more. */
static void ofd_restore(void) {
    if (ofd_installed && view_cas_bytes(OFD_FN, ofd_patched, ofd_head, 5)) {
        ofd_installed = 0;
        ofd_why = "off";
    } else if (ofd_installed) {
        ofd_why = "restore";
    }
}
/* 1 while the entry is ours (or the hook is off). */
static int ofd_intact(void) {
    return !ofd_installed || !memcmp(X4P(OFD_FN), ofd_patched, 5);
}

/* ---- Status ---- */

/* " discovery=installed/asked/own/passes/listed/refused/why", appended to the MPP row. */
static int ofd_status(char *out, size_t cap) {
    status_row row = status_continue(out, cap);
    status_key(&row, "discovery");
    status_append_int(&row, ofd_installed);
    status_append_text(&row, "/");
    status_append_i64(&row, ofd_asked);
    status_append_text(&row, "/");
    status_append_i64(&row, ofd_own);
    status_append_text(&row, "/");
    status_append_i64(&row, ofd_passes);
    status_append_text(&row, "/");
    status_append_i64(&row, ofd_listed_count);
    status_append_text(&row, "/");
    status_append_i64(&row, ofd_refused);
    status_append_text(&row, "/");
    status_append_text(&row, ofd_why);
    return status_length(&row);
}
