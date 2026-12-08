/* Escort present: a ship that protects a player's own ship is drawn in that player's colour, as an ally.
 * X4 colours a ship green only when the player's faction owns it, so a story wingman showed as a stranger.
 * On this client only, X4's two UI tests of "the player's own" say yes for this player's escorts: the target
 * brackets, the target monitor, the map and the HUD radar. Ownership in the simulation stays X4's.
 * Turn on: native_gate_escort_present (on in every session; Windows gate; display only).
 * Limits: at most 16 escorts; the probe refreshes the set every half second.
 * History: docs/native/history/escort_present.md */

/* Entry points (the Lua surface is presentation/render/lua/escort_present_lua.h).
 *   esc_arm()                    gate.escort_present(1): UI thread at arming
 *   esc_set(ids, n)              gate.escort_present_set(...), UI thread every half second
 *   esc_rel_own(component)       called by X4: the UI's "own property" test, through the near page's stub
 *   esc_map_own(component)       called by X4: the map colour's two calls, through the near page's stub
 *   esc_restore()                players/input/pilot_native.h pnat_restore, at the session end
 *   esc_status(out, capacity)    gate.escort_present_status(): the ESCORT_PRESENT row */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_escort_present   default on; needs native_gate_player_groups and native_gate_ui_replay.
 * No stop reason: a refusal at arming names why in the row (pins, page, protect, rel_entry, map_call). */

/* ---- X4 code it changes ---- */

#define ESC_REL 0x8c71e0u /* the UI's "own property" test of a component */
#define ESC_REL_SIZE 0x100u
#define ESC_REL_SHA "66467379c0487224c5fe4a1973e1478d83ced9741010cc13b5e71e243fecfed6"
static const unsigned char esc_rel_head[5] = {0x48, 0x89, 0x5c, 0x24, 0x20}; /* mov [rsp+0x20],rbx */
static const uint32_t esc_rel_callers[3] = {0xafe421u, 0xb06517u, 0xb068ceu}; /* GetRelationStatus, 3, 4 */
#define ESC_MAP 0xdb6770u /* UniverseMapBehavior: an object's icon colour (the map, the HUD radar) */
#define ESC_MAP_SIZE 0x140u
#define ESC_MAP_SHA "406a035b7327c53516608ea71652af39a04acbaafb32260649c82372fc101150"
#define ESC_OWNED 0x3e88d0u /* the player faction owns it and it is not the player's own ship */
static const uint32_t esc_map_sites[2] = {0xdb6823u,
                                          0xdb6865u}; /* call 0x3e88d0, rcx = the object (mov rcx,rbx) */
#define ESC_SITES 2u
#define ESC_REL_STUB 0x00u /* on this module's own near page */
#define ESC_REL_TRAMPOLINE 0x20u /* mov [rsp+0x20],rbx; then on at +5 */
#define ESC_MAP_STUB 0x40u
#define ESC_MAX 16u
typedef unsigned char (*esc_fn)(unsigned char *component);

/* ---- State ---- */

/* Our near page with the two stubs and the trampoline: UI thread at arming. */
static unsigned char *esc_page;
/* Which sites are ours and their bytes: UI thread at arming, the session end's restore. */
static int esc_armed, esc_rel_installed, esc_map_installed[ESC_SITES];
static unsigned char esc_rel_patched[5], esc_map_original[ESC_SITES][5], esc_map_patched[ESC_SITES][5];
/* The escort set: the UI thread writes it, the hooks read it on any thread; the count is published last. */
static volatile uint64_t esc_ids[ESC_MAX];
static volatile LONG esc_count;
/* Counters of the status row: any thread, interlocked. */
static volatile LONG64 esc_rel_hits, esc_map_hits, esc_sets;
static const char *esc_why = "-"; /* the last refusal at arming */
static esc_fn esc_rel_test, esc_owned_test; /* tests: X4's two functions */

/* ---- The escort set ---- */

/* 1 when the component is one of this client's escorts, matched by its ID; X4 hands both hooks a live
 * component. */
static int esc_has(const unsigned char *component) {
    LONG n = esc_count;
    uint64_t id;
    if (n <= 0 || !component) {
        return 0;
    }
    memcpy(&id, component + 8, 8);
    for (LONG i = 0; i < n && i < (LONG)ESC_MAX; i++) {
        if (esc_ids[i] == id) {
            return 1;
        }
    }
    return 0;
}
/* This client's set, whole: a new list replaces the old one, and 0 IDs clear it. 1 taken, 0 refused (too
 * many). The hooks may read it on another thread, so the count goes to 0 first and to the new length last. */
static int esc_set(const uint64_t *ids, unsigned n) {
    if (n > ESC_MAX) {
        return 0;
    }
    InterlockedExchange(&esc_count, 0);
    for (unsigned i = 0; i < n; i++) {
        esc_ids[i] = ids[i];
    }
    InterlockedExchange(&esc_count, (LONG)n);
    InterlockedIncrement64(&esc_sets);
    return 1;
}

/* ---- The two answers ---- */

/* The UI's "own property" test: yes for an escort, else X4's own answer through the trampoline. */
static __attribute__((noinline)) unsigned char esc_rel_own(unsigned char *component) {
    if (esc_has(component)) {
        InterlockedIncrement64(&esc_rel_hits);
        return 1;
    }
    return (esc_rel_test ? esc_rel_test : (esc_fn)(void *)(esc_page + ESC_REL_TRAMPOLINE))(component);
}
/* The map colour's "the player faction owns it" test: yes for an escort, else X4's own function. */
static __attribute__((noinline)) unsigned char esc_map_own(unsigned char *component) {
    if (esc_has(component)) {
        InterlockedIncrement64(&esc_map_hits);
        return 1;
    }
    return (esc_owned_test ? esc_owned_test : (esc_fn)(void *)(X4B(pnat_base, ESC_OWNED)))(component);
}

/* ---- Pins, arm, restore ---- */

/* 1 when X4's code is the pinned one: the "own property" test with its first instruction, the map colour with
 * its two calls, and the three UI exports that call the test. */
static int esc_pins(void) {
    if (!pnat_base || !hash_ok(X4B(pnat_base, ESC_REL), ESC_REL_SIZE, ESC_REL_SHA) ||
        memcmp(X4B(pnat_base, ESC_REL), esc_rel_head, sizeof(esc_rel_head))) {
        return 0;
    }
    if (!hash_ok(X4B(pnat_base, ESC_MAP), ESC_MAP_SIZE, ESC_MAP_SHA)) {
        return 0;
    }
    for (unsigned i = 0; i < ESC_SITES; i++) {
        int32_t rel;
        memcpy(&rel, X4B(pnat_base, esc_map_sites[i]) + 1, 4);
        if (X4B(pnat_base, esc_map_sites[i])[0] != 0xe8 || X4REL(esc_map_sites[i] + 5u, rel) != ESC_OWNED ||
            ((esc_map_sites[i] + 4) & ~15u) != (esc_map_sites[i] & ~15u)) {
            return 0;
        }
    }
    for (unsigned i = 0; i < 3; i++) {
        int32_t rel;
        memcpy(&rel, X4B(pnat_base, esc_rel_callers[i]) + 1, 4);
        if (X4B(pnat_base, esc_rel_callers[i])[0] != 0xe8 || X4REL(esc_rel_callers[i] + 5u, rel) != ESC_REL) {
            return 0;
        }
    }
    return ((ESC_REL + 4) & ~15u) == (ESC_REL & ~15u);
}
/* X4's bytes back; the module is unarmed once all three sites are X4's again. */
static void esc_restore(void) {
    if (esc_rel_installed && pview_cas(ESC_REL, esc_rel_patched, esc_rel_head, 5)) {
        esc_rel_installed = 0;
    }
    for (unsigned i = 0; i < ESC_SITES; i++) {
        if (esc_map_installed[i] && pview_cas(esc_map_sites[i], esc_map_patched[i], esc_map_original[i], 5)) {
            esc_map_installed[i] = 0;
        }
    }
    if (!esc_rel_installed && !esc_map_installed[0] && !esc_map_installed[1]) {
        esc_armed = 0;
    }
}
/* The stubs on our near page, then the test's entry jump and the map colour's two calls; 0 and why when
 * refused. */
static int esc_arm(void) {
    DWORD old, ignored;
    int32_t rel;
    if (esc_armed) {
        return 1;
    }
    if (!esc_pins()) {
        esc_why = "pins";
        return 0;
    }
    if (!esc_page && !(esc_page = pslot_alloc_page())) {
        esc_why = "page";
        return 0;
    }
    if (!VirtualProtect(esc_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        esc_why = "protect";
        return 0;
    }
    memset(esc_page, 0xcc, 0x60);
    pview_abs_jump(esc_page + ESC_REL_STUB, (void *)esc_rel_own);
    memcpy(esc_page + ESC_REL_TRAMPOLINE, esc_rel_head, sizeof(esc_rel_head));
    pview_abs_jump(esc_page + ESC_REL_TRAMPOLINE + sizeof(esc_rel_head),
                   X4B(pnat_base, ESC_REL) + sizeof(esc_rel_head));
    pview_abs_jump(esc_page + ESC_MAP_STUB, (void *)esc_map_own);
    if (!VirtualProtect(esc_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        esc_why = "protect";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), esc_page, PVIEW_PAGE);
    esc_rel_hits = esc_map_hits = esc_sets = 0;
    esc_why = "-";
    rel = (int32_t)((intptr_t)(esc_page + ESC_REL_STUB) - (intptr_t)(X4B(pnat_base, ESC_REL) + 5));
    esc_rel_patched[0] = 0xe9;
    memcpy(esc_rel_patched + 1, &rel, 4);
    if (!pview_cas(ESC_REL, esc_rel_head, esc_rel_patched, 5)) {
        esc_why = "rel_entry";
        return 0;
    }
    esc_rel_installed = 1;
    for (unsigned i = 0; i < ESC_SITES; i++) {
        memcpy(esc_map_original[i], X4B(pnat_base, esc_map_sites[i]), 5);
        rel = (int32_t)((intptr_t)(esc_page + ESC_MAP_STUB) -
                        (intptr_t)(X4B(pnat_base, esc_map_sites[i]) + 5));
        esc_map_patched[i][0] = 0xe8;
        memcpy(esc_map_patched[i] + 1, &rel, 4);
        if (!pview_cas(esc_map_sites[i], esc_map_original[i], esc_map_patched[i], 5)) {
            esc_why = "map_call";
            esc_restore();
            return 0;
        }
        esc_map_installed[i] = 1;
    }
    esc_armed = 1;
    return 1;
}

/* ---- Status ---- */

/* The ESCORT_PRESENT row. */
static int esc_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", esc_armed);
    status_int(&row, "set", esc_count);
    status_i64(&row, "sets", esc_sets);
    status_i64(&row, "rel", esc_rel_hits);
    status_i64(&row, "map", esc_map_hits);
    status_text(&row, "why", esc_why);
    return status_end(&row);
}
