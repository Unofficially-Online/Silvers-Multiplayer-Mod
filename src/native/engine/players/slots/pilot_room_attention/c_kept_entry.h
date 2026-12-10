/* players/slots/pilot_room_attention, kept C part: a room class's slot 703 entry. */
static void **prat_entry(unsigned i) {
    return (void **)(X4B(pnat_base, prat_vtables[i]) + 8u * PRAT_SLOT);
}
