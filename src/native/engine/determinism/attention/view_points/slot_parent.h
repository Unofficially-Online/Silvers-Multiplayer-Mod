/* Read the simulation parent even when presentation has lent player one a guest's room.
 * The two samples cover a scope that starts or ends during the guarded read. */
static x4_component view_slot_parent(unsigned slot) {
    if (!slot || slot > PILOT_SLOTS) {
        return x4_component_none();
    }
    unsigned char *player = slot == 1 ? pslot_p1 : pslots[slot].player;
    if (!player || (slot != 1 && !pslots[slot].seated)) {
        return x4_component_none();
    }
    const LONG before = slot == 1 && InterlockedCompareExchange(&pres_parent_swapped, 0, 0);
    x4_component parent = x4_component_none();
    if (!x4_component_read_parent(x4_component_from_pointer(player), &parent)) {
        return x4_component_none();
    }
    if (slot == 1 && (before || InterlockedCompareExchange(&pres_parent_swapped, 0, 0))) {
        return x4_component_from_pointer(pres_parent_saved);
    }
    return parent;
}
