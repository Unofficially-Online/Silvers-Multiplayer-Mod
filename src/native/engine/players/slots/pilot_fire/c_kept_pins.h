/* Pilot fire, kept C part (C in both builds: at its place in install.h, after the Rust build's shell):
 * the pins, checked once: the hashes of X4's code and the vtable entries of the tables in types.h, which
 * the tests read too. pfire_pins_checked is the Rust state in the Rust build. */

static int pfire_pins(void) {
    if (!pfire_pins_checked) {
        pfire_pins_checked = 1;
        for (unsigned i = 0; i < sizeof(pfire_pins_list) / sizeof(*pfire_pins_list); i++) {
            if (!hash_ok(X4P(pfire_pins_list[i].rva), pfire_pins_list[i].size, pfire_pins_list[i].sha)) {
                pfire_pins_checked = -1;
            }
        }
        for (unsigned i = 0; i < sizeof(pfire_vtable_slots) / sizeof(*pfire_vtable_slots); i++) {
            uintptr_t entry = 0;
            if (!read_local(X4P(PFIRE_MINDLESS_VTABLE) + pfire_vtable_slots[i].slot, &entry, 8) ||
                entry != (uintptr_t)(X4P(pfire_vtable_slots[i].target))) {
                pfire_pins_checked = -1;
            }
        }
        for (unsigned i = 0; i < sizeof(pfire_player_slots) / sizeof(*pfire_player_slots); i++) {
            uintptr_t entry = 0;
            if (!read_local(X4P(pfire_player_slots[i].vtable) + pfire_player_slots[i].slot, &entry, 8) ||
                entry != (uintptr_t)(X4P(pfire_player_slots[i].target))) {
                pfire_pins_checked = -1;
            }
        }
    }
    return pfire_pins_checked == 1;
}
