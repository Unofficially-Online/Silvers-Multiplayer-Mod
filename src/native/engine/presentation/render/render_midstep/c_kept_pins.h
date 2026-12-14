/* Render midstep, kept C part: the pins' check (three of its five pins are not yet X4 facts). */

static int rmid_pins(void) {
    if (!rmid_pins_checked) {
        int ok = 1;
        for (unsigned i = 0; ok && i < sizeof(rmid_pin_table) / sizeof(*rmid_pin_table); i++) {
            ok = hash_ok(X4P(rmid_pin_table[i].rva), rmid_pin_table[i].size, rmid_pin_table[i].sha);
            if (!ok) {
                rmid_why = i == 0   ? "pin_main_loop"
                           : i == 1 ? "pin_frametick"
                           : i == 2 ? "pin_moveworker"
                           : i == 3 ? "pin_prepass"
                                    : "pin_frame_token";
            }
        }
        rmid_pins_checked = ok ? 1 : -1;
    }
    return rmid_pins_checked == 1;
}
