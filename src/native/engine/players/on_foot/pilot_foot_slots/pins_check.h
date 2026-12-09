/* Pilot foot slots, part: the pins' check (C in both builds: c_kept.h; X4EXPECT has no Rust form yet). */

static int fpcb_pin_hash(const unsigned char *base, unsigned rva, unsigned size,
                         const char *sha); /* players/camera/fpc_base.h: its hooked function as X4 has it */
static int pfslot_pins(void) {
    if (!pfslot_pins_checked) {
        int ok = 1;
        for (unsigned i = 0; ok && i < PFSLOT_PIN_COUNT; i++) {
            if (pfslot_pin_table[i].sha[0] == '-') {
                ok = !memcmp(
                        X4P(pfslot_pin_table[i].rva),
                        X4EXPECT(pfslot_pin_table[i].rva, pfslot_handler_bytes, sizeof(pfslot_handler_bytes)),
                        sizeof(pfslot_handler_bytes));
            } else if (pfslot_pin_table[i].rva == PFSLOT_FPC_UPDATE) {
                /* the walking update holds the view scenes' frame jump once that group is in: as X4's */
                static unsigned char copy[0x1a6f];
                const unsigned size = pfslot_pin_table[i].size;
                ok = size <= sizeof(copy) && read_local(X4P(PFSLOT_FPC_UPDATE), copy, size) &&
                     rc_read_original(PFSLOT_FPC_UPDATE, copy, size) &&
                     hash_ok(copy, size, pfslot_pin_table[i].sha);
            } else {
                ok = fpcb_pin_hash(image, pfslot_pin_table[i].rva, pfslot_pin_table[i].size,
                                   pfslot_pin_table[i].sha);
            }
            if (!ok) {
                pin_failed_rva = pfslot_pin_table[i].rva;
            }
        }
        /* The call the stub replaces: a call of the walking update. */
        if (ok && !(ok = X4P(PFSLOT_CALL_SITE)[0] == 0xe8 &&
                         X4REL(PFSLOT_CALL_SITE + 5u, *(const int32_t *)(X4P(PFSLOT_CALL_SITE) + 1)) ==
                                 PFSLOT_FPC_UPDATE)) {
            pin_failed_rva = PFSLOT_CALL_SITE;
        }
        pfslot_pins_checked = ok ? 1 : -1;
    }
    return pfslot_pins_checked == 1;
}
