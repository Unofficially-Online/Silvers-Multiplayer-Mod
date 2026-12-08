/* Pilot foot slots, part: the pilot chair's pins and arming. */

/* ---- The pilot chair's pins and arming (gate.pilot_chair, after gate.pilot_foot_slots) ---- */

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
static void pchair_use_image(void) {
    pchair_fn.allocate = (void *(*)(size_t, uintptr_t, uintptr_t, uintptr_t, unsigned))(X4P(PCHAIR_ALLOCATE));
    pchair_fn.event = (void *(*)(void *, int, void *, unsigned char, unsigned char))(X4P(PCHAIR_EVENT));
    pchair_fn.post = (void (*)(void *, void *, double, unsigned char))(X4P(PCHAIR_POST));
    pchair_fn.character = (unsigned char *(*)(void *))(X4P(PCHAIR_CHARACTER));
    pchair_fn.trigger_id = (int (*)(uintptr_t, const void *))(X4P(PCHAIR_TRIGGER_ID));
}
/* After gate.pilot_foot_slots (its lookup and the tag), before the first tick; identical rerun 1. */
static int pchair_arm_using(void) {
    if (pchair_armed) {
        return 1;
    }
    if (!pfslot_armed) {
        return pstk_arm_refuse("chair_without_foot_slots");
    }
    if (!pchair_fn.allocate || !pchair_fn.event || !pchair_fn.post || !pchair_fn.character ||
        !pchair_fn.trigger_id) {
        return pstk_arm_refuse("chair_functions");
    }
    memset(pchairs, 0, sizeof(pchairs));
    pchair_digest = PCHAIR_DOMAIN;
    pchair_hold = 0;
    pchair_failed = 0;
    pchair_stage = "live";
    pchair_why = "-";
    pchair_armed = 1;
    return 1;
}
static int pchair_arm(void) {
    if (!pchair_armed) {
        if (stats.issued) {
            return pstk_arm_refuse("chair_after_first_tick");
        }
        if (GetCurrentThreadId() != ui_thread) {
            return pstk_arm_refuse("thread");
        }
        if (!pchair_pins()) {
            snprintf(pstk_arm_why, sizeof(pstk_arm_why), "pins_chair:%x", pin_failed_rva);
            return 0;
        }
        pchair_use_image();
    }
    return pchair_arm_using();
}
