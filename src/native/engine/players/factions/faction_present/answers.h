/* Faction present, part: the entries' answers: knowledge, info, builds, people. */

/* ---- Shared knowledge ---- */

/* The "known to" entry: X4's own test on the trampoline. Inside the scope the slot's own faction also knows
 * what the simulation's player faction knows. */
static __attribute__((noinline)) unsigned char fpres_known_to(void *set, void *faction) {
    const fpres_known_fn original = fpres_known_test
                                            ? fpres_known_test
                                            : (fpres_known_fn)(void *)(pslot_page + FPRES_KNOWN_TRAMPOLINE);
    unsigned char known = original(set, faction);
    if (!known && fpres_open && faction == (void *)fpres_own && GetCurrentThreadId() == ui_thread &&
        original(set, fpres_canonical)) {
        InterlockedIncrement64(&fpres_known_shared);
        known = 1;
    }
    return known;
}

/* ---- Whose player faction ---- */

/* X4's player faction as the simulation knows it, whatever scope holds another in g_PlayerFaction now. */
static void *fpres_true_player(void) {
    if (fpres_open) {
        return fpres_canonical;
    }
    if (fpres_sim_slot) {
        return fpres_sim_saved;
    }
    if (uitrade_scope_open) {
        return uitrade_scope_saved;
    }
    if (mpp_faction_open) {
        return mpp_faction_saved;
    }
    if (uifac_view_open) {
        return uifac_view_saved;
    }
    void *volatile *cell = fpres_cell_test ? fpres_cell_test() : uitrade_player_faction();
    return cell ? *cell : NULL;
}
/* A player's own faction of this session, by its id (x4lan_player<k>: the session's pool factions). */
static int fpres_pool_faction(const unsigned char *faction) {
    uint64_t size = 0, capacity = 0;
    memcpy(&size, faction + FPRES_F_ID + 0x10, 8);
    memcpy(&capacity, faction + FPRES_F_ID + 0x18, 8);
    return capacity < 16 && size > 12 && size < 16 && !memcmp(faction + FPRES_F_ID, "x4lan_player", 12);
}

/* ---- Own property's information ---- */

/* The "info unlocked" entry: a player's own faction's property is unlocked; the rest is X4's answer. */
static __attribute__((noinline)) unsigned char fpres_info(void *manager, int kind, unsigned char *component) {
    if (component) {
        unsigned char *owner = fpres_owner_test ? fpres_owner_test(component) : uitrade_owner(component);
        if (owner && ((fpres_open && owner == fpres_own) || fpres_pool_faction(owner))) {
            InterlockedIncrement64(&fpres_info_own);
            return 1;
        }
    }
    return (fpres_info_test ? fpres_info_test : (fpres_info_fn)(void *)(pslot_page + FPRES_INFO_TRAMPOLINE))(
            manager, kind, component);
}

/* ---- Builds of a player's own faction ---- */

/* Around the simulation's update of a container: its owner as X4's player faction when that is a slot's own
 * faction. 1 opened (fpres_sim_leave closes it). On the frame thread only, and not inside another scope that
 * set the player faction for its own reason. */
static int fpres_sim_enter(void *container) {
    if (!fpres_armed || fpres_open || fpres_sim_slot || !container || uitrade_scope_open || pstk_scope_slot ||
        GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    void *volatile *cell = fpres_cell_test ? fpres_cell_test() : uitrade_player_faction();
    void *now = cell ? *cell : NULL;
    unsigned char *owner = fpres_owner_test ? fpres_owner_test(container) : uitrade_owner(container);
    if (!now || !owner || owner == now || !fpres_pool_faction(owner)) {
        return 0;
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if ((fpres_slot_faction_test ? fpres_slot_faction_test(k) : uitrade_slot_faction(k)) !=
            (void *)owner) {
            continue;
        }
        /* Slot k's library in X4's player: asked while the player faction is still the simulation's. */
        rsch_view_enter(k);
        fpres_sim_saved = now;
        *cell = owner;
        fpres_sim_slot = k;
        InterlockedIncrement64(&fpres_sim_scopes);
        return 1;
    }
    return 0;
}
/* The simulation's player faction and X4's player library back. */
static void fpres_sim_leave(void) {
    if (!fpres_sim_slot) {
        return;
    }
    void *volatile *cell = fpres_cell_test ? fpres_cell_test() : uitrade_player_faction();
    const unsigned k = fpres_sim_slot;
    *cell = fpres_sim_saved;
    fpres_sim_slot = 0;
    fpres_sim_saved = NULL;
    rsch_view_leave(k);
}

/* ---- A faction's people ---- */

/* The character lookup's entry: one faction that is a player's own is asked as the player faction. */
static __attribute__((noinline)) void *fpres_cast(void *definitions, void *tags, void *a3,
                                                  unsigned char *factions, unsigned char flag, void *a6) {
    const fpres_cast_fn original =
            fpres_cast_test ? fpres_cast_test : (fpres_cast_fn)(void *)(pslot_page + FPRES_CAST_TRAMPOLINE);
    if (fpres_armed && factions) {
        uint64_t capacity = 0, size = 0;
        void *data = NULL, *faction = NULL;
        memcpy(&capacity, factions + 0x10, 8);
        memcpy(&size, factions + 0x18, 8);
        if (size == 1) {
            if (capacity == 2) {
                data = factions;
            } else {
                memcpy(&data, factions, 8);
            }
            if (data) {
                memcpy(&faction, data, 8);
            }
            void *player = fpres_true_player();
            if (faction && player && faction != player &&
                (fpres_pool_faction(faction) || (fpres_open && faction == (void *)fpres_own))) {
                unsigned char asked[0x20] = {0};
                uint64_t two = 2, one = 1;
                memcpy(asked, &player, 8);
                memcpy(asked + 0x10, &two, 8);
                memcpy(asked + 0x18, &one, 8);
                InterlockedIncrement64(&fpres_cast_player);
                return original(definitions, tags, a3, asked, flag, a6);
            }
        }
    }
    return original(definitions, tags, a3, factions, flag, a6);
}
