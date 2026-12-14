/* UI faction, part: the faction view. */

/* ---- The faction view ---- */

/* Factions mode, this client's own menus only: g_PlayerFaction is this client's slot faction while a stock
 * menu function the Lua half wraps runs, so the stock queries answer the slot's own faction. UI thread, local
 * phase only; a pass never finds it open. */
static int uifac_view_open, uifac_view_settings;
static void *uifac_view_saved, *uifac_view_faction;
static volatile LONG64 uifac_views, uifac_views_nested, uifac_views_refused;
/* X4's player faction as the simulation knows it (the view's saved one while the view is open). */
static void *uifac_player_faction(void) {
    return fpres_open        ? fpres_canonical
           : fpres_sim_slot  ? fpres_sim_saved
           : uifac_view_open ? uifac_view_saved
                             : *uitrade_player_faction();
}
/* Slot k's faction against X4's player faction: 0 the same (coop, slot 1), 1 another, -1 none (no ship). */
static int uifac_slot_relation(unsigned slot, void **faction) {
    *faction = uitrade_slot_faction(slot);
    if (!*faction) {
        return -1;
    }
    return *faction == uifac_player_faction() ? 0 : 1;
}
/* Opens the view: 1 opened, 2 open already (the outer call closes it), 0 not needed (the slot's faction is
 * the player faction), -1 refused (not a local phase of this client's UI, an apply, a scope). */
static int uifac_view_enter(void) {
    if (uifac_view_open && GetCurrentThreadId() == ui_thread) {
        InterlockedIncrement64(&uifac_views_nested);
        return 2;
    }
    if (!uifac_armed || uitrade_scope_open || GetCurrentThreadId() != ui_thread ||
        InterlockedCompareExchange(&uirep_replaying, 0, 0) || uirep_stopped || pstk_scope_slot ||
        !uirep_local_phase()) {
        InterlockedIncrement64(&uifac_views_refused);
        return -1;
    }
    void *faction = NULL;
    int relation = uifac_slot_relation(pstk_capture_slot, &faction);
    if (relation < 0) {
        InterlockedIncrement64(&uifac_views_refused);
        return -1;
    }
    if (!relation) {
        return 0;
    }
    uifac_view_saved = *uitrade_player_faction();
    uifac_view_faction = faction;
    *uitrade_player_faction() = faction;
    uifac_view_open = 1;
    /* The slot's own settings in X4's player's fields. */
    uifac_view_settings = pss_armed && pss_view_enter(pstk_capture_slot);
    InterlockedIncrement64(&uifac_views);
    return 1;
}
/* Closes the view: 1 as it was opened, or nothing open; 0 g_PlayerFaction changed inside (put back all the
 * same; the replay stops). */
static int uifac_view_leave(void) {
    if (!uifac_view_open) {
        return 1;
    }
    int held = uifac_view_settings ? pss_view_leave() : 1;
    uifac_view_settings = 0;
    int ok = *uitrade_player_faction() == uifac_view_faction && held;
    *uitrade_player_faction() = uifac_view_saved;
    uifac_view_open = 0;
    uifac_view_saved = uifac_view_faction = NULL;
    return ok;
}
