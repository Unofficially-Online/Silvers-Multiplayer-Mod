/* Cover slots, part: the docked menu's four readers, answered for slot k on client k. */

/* The player the readers answer for: slot k's (>= 2) on its own client, in that client's UI (a local phase),
 * never in an apply, the probe's frame or a slot's scope; NULL: X4's function. */
static unsigned char *pcov_view_player(void) {
    if (pcov_view_test) {
        return pcov_view_test();
    }
    const unsigned k = pres_slot;
    if (!pcov_installed || k < 2 || k > PILOT_SLOTS || pstk_scope_slot || GetCurrentThreadId() != ui_thread ||
        !uirep_local_phase() || InterlockedCompareExchange(&uirep_replaying, 0, 0) ||
        InterlockedCompareExchange(&rid_probe_frame, 0, 0)) {
        return NULL;
    }
    return pslots[k].player;
}
static int pcov_is(unsigned char *component, int cls) {
    return component &&
           ((unsigned char (*)(void *, int))pcov_vtable(component)[PCOV_SLOT_IS_CLASS])(component, cls) != 0;
}
/* Slot 723 of a controllable (0x44d0e0) for a given player: the controllable's defaults allow the player's
 * cover, or the player's ability table names it. */
static unsigned char pcov_coverable_for(unsigned char *player, unsigned char *controllable) {
    const unsigned char *defaults = pcov_fn.ctrl_defaults(pcov_load(controllable + PCOV_SHIP_MACRO));
    unsigned char allowed = 0;
    if (defaults && read_local(defaults + PCOV_CTRL_ALLOWED, &allowed, 1) && allowed) {
        return 1;
    }
    return pcov_fn.ability(player, controllable) != NULL;
}
/* CanPlayerActivateCoverAbility (0x177680) for a given player: no cooldown time on its blackboard, or that
 * time passed. */
static unsigned char pcov_can_for(unsigned char *player, double now) {
    uint64_t key = 0;
    if (!read_local(X4B(pcov_base, PCOV_COOLDOWN_KEY), &key, 8)) {
        return 1;
    }
    unsigned char *const header = player + PCOV_BLACKBOARD, *node = pcov_load(header + 8), *found = header;
    for (unsigned depth = 0; node && depth < 64; depth++) {
        uint64_t at = 0;
        memcpy(&at, node + 0x20, 8);
        if (at < key) {
            node = pcov_load(node + 0x10);
        } else {
            found = node;
            node = pcov_load(node + 8);
        }
    }
    uint64_t at = 0;
    if (found == header || (memcpy(&at, found + 0x20, 8), key < at)) {
        return 1;
    }
    const unsigned char *value = pcov_load(found + 0x48);
    int type = 0;
    double time = 0;
    if (!value || !read_local(value, &type, 4) || type != 8 || !read_local(value + 8, &time, 8) ||
        !(time > -0.9999)) {
        return 1;
    }
    return !(now < time);
}
static const char *pcov_ui_ability(uint64_t id) {
    unsigned char *player = pcov_view_player(), *ship = player ? uirep_component(id) : NULL;
    if (!ship || !pcov_is(ship, PCOV_CLASS_SHIP)) {
        InterlockedIncrement64(&pcov_reads_stock[PCOV_R_ABILITY]);
        return ((const char *(*)(uint64_t))pcov_original[PCOV_R_ABILITY])(id);
    }
    InterlockedIncrement64(&pcov_reads_slot[PCOV_R_ABILITY]);
    return pcov_faction_id(pcov_fn.ability(player, ship));
}
static unsigned char pcov_ui_coverable(uint64_t id) {
    unsigned char *player = pcov_view_player(), *object = player ? uirep_component(id) : NULL;
    if (!object || !pcov_is(object, PCOV_CLASS_CONTROLLABLE) ||
        pcov_vtable(object)[PCOV_SLOT_COVERABLE] != pcov_coverable_fn) {
        InterlockedIncrement64(&pcov_reads_stock[PCOV_R_COVERABLE]);
        return ((unsigned char (*)(uint64_t))pcov_original[PCOV_R_COVERABLE])(id);
    }
    InterlockedIncrement64(&pcov_reads_slot[PCOV_R_COVERABLE]);
    return pcov_coverable_for(player, object);
}
static unsigned char pcov_ui_can(void) {
    unsigned char *player = pcov_view_player();
    double now = 0;
    if (!player || !pnat_time_tls(&now)) {
        InterlockedIncrement64(&pcov_reads_stock[PCOV_R_CAN]);
        return ((unsigned char (*)(void))pcov_original[PCOV_R_CAN])();
    }
    InterlockedIncrement64(&pcov_reads_slot[PCOV_R_CAN]);
    return pcov_can_for(player, now);
}
static const char *pcov_ui_cover(void) {
    unsigned char *player = pcov_view_player();
    if (!player) {
        InterlockedIncrement64(&pcov_reads_stock[PCOV_R_COVER]);
        return ((const char *(*)(void))pcov_original[PCOV_R_COVER])();
    }
    InterlockedIncrement64(&pcov_reads_slot[PCOV_R_COVER]);
    if (!pcov_has_cover(player)) {
        return "";
    }
    const unsigned char *faction = ((unsigned char *(*)(void *))pcov_vtable(player)[PCOV_SLOT_COVER])(player);
    return faction ? pcov_faction_id(faction) : "";
}
static void *const pcov_wrappers[PCOV_READS] = {(void *)pcov_ui_ability, (void *)pcov_ui_coverable,
                                                (void *)pcov_ui_can, (void *)pcov_ui_cover};
