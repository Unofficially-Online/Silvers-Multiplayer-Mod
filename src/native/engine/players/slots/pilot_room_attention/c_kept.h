/* players/slots/pilot_room_attention, kept C part: the pins, the arming check, the entry swaps to the C name
 * prat_room_attention (tests compare it), the restore and the tick check. */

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
