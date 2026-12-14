/* Pilot foot slots, part: the pilot chair's pins' check (C only; Rust: pins_verify.rs). */

static int pchair_pins(void) {
    if (!pchair_pins_checked) {
        int ok = 1;
        for (unsigned i = 0; ok && i < PCHAIR_PIN_COUNT; i++) {
            if (!(ok = hash_ok(X4P(pchair_pin_table[i].rva), pchair_pin_table[i].size,
                               pchair_pin_table[i].sha))) {
                pin_failed_rva = pchair_pin_table[i].rva;
            }
        }
        /* The trigger table's entries: the name's address (relocated in the game, the file's base in a mapped
         * copy) and the id the posts use. */
        for (unsigned i = 0; ok && i < sizeof(pchair_triggers) / sizeof(*pchair_triggers); i++) {
            uint64_t at = 0;
            int32_t id = 0;
            const size_t n = strlen(pchair_triggers[i].text) + 1;
            memcpy(&at, X4P(pchair_triggers[i].entry), 8);
            memcpy(&id, X4P(pchair_triggers[i].entry) + 8, 4);
            ok = (at == (uint64_t)(uintptr_t)(X4P(pchair_triggers[i].name)) ||
                  at == 0x140000000ull + x4_rva(pchair_triggers[i].name)) &&
                 id == pchair_triggers[i].id &&
                 !memcmp(X4P(pchair_triggers[i].name), pchair_triggers[i].text, n);
            if (!ok) {
                pin_failed_rva = pchair_triggers[i].entry;
            }
        }
        pchair_pins_checked = ok ? 1 : -1;
    }
    return pchair_pins_checked == 1;
}
