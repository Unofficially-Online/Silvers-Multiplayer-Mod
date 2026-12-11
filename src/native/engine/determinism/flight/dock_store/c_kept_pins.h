/* Dock store, kept C part: the pins (dks_pins_at's code bytes, then each call still X4's call of the rule),
 * C in both builds after dks_original. */

static int dks_pins(void) {
    for (unsigned i = 0; i < sizeof(dks_pins_at) / sizeof(*dks_pins_at); i++) {
        unsigned char now[32];
        if (!read_local(X4P(dks_pins_at[i].rva), now, dks_pins_at[i].size) ||
            memcmp(now, dks_pins_at[i].code, dks_pins_at[i].size)) {
            pin_failed_rva = dks_pins_at[i].rva;
            return 0;
        }
    }
    for (unsigned i = 0; i < DKS_SITES; i++) {
        unsigned char want[5], now[5];
        dks_original(i, want);
        if (!read_local(X4P(dks_sites[i].rva), now, 5) || memcmp(now, want, 5)) {
            pin_failed_rva = dks_sites[i].rva;
            return 0;
        }
    }
    return 1;
}
