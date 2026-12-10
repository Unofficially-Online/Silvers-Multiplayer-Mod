/* Virtual players, kept C part (C in both builds; the Rust build includes it after its shell): the pins of
 * c_kept_tables.h, checked once (pilot_native's stock arming checks them too; the tests set the state). */

static int vpl_pins_checked;
static int vpl_pins(void) {
    if (!vpl_pins_checked) {
        int ok = 1;
        for (unsigned i = 0; ok && i < VPL_PIN_COUNT; i++) {
            if (!(ok = hash_ok(X4P(vpl_pin_table[i].rva), vpl_pin_table[i].size, vpl_pin_table[i].sha))) {
                pin_failed_rva = vpl_pin_table[i].rva;
            }
        }
        vpl_pins_checked = ok ? 1 : -1;
    }
    return vpl_pins_checked == 1;
}
