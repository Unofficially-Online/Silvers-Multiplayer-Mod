/* Pilot stock, part: the control options the stock path reads: in every step's receipt, held at the session's
 * values. */

/* ---- The options ---- */

/* Settings the stock path reads that are user options; the response curve is
 * sampled through its own evaluator (its points live on the heap). */
/* Option bytes: auto roll, stop ship in menus, aim assist (eight), collision avoidance, boost toggle, shoot
 * at the cursor. */
static const unsigned pstk_options[] = {0x2f4b9be, 0x2f4b9bf, 0x2f4b9c0, 0x2f4b9c1, 0x2f4b9c2,
                                        0x2f4b9c3, 0x2f4b9c4, 0x2f4b9c5, 0x2f4b9c6, 0x2f4b9c7,
                                        0x2f4b9cc, 0x38f52d7, 0x38f52d8};
/* Input object fields: throttle axis mode, inverted steering (two), yaw into roll (four). */
static const unsigned pstk_input_fields[] = {0x8e20, 0x905b, 0x905c, 0x912c, 0x912d, 0x912e, 0x912f};
/* Input configuration fields (offset, size): the control settings, then aim assist angle and range. */
static const struct {
    unsigned offset, size;
} pstk_config_fields[] = {{0x68, 4}, {0x6c, 4}, {0x80, 8}, {0x88, 8},
                          {0x90, 4}, {0x94, 4}, {0xc8, 4}, {0x294, 4}};
/* X4's input object and its configuration. */
static int pstk_settings_objects(unsigned char *base, unsigned char **input, unsigned char **config) {
    *input = *config = NULL;
    return sample_read(X4B(base, 0x6cf1560), input, 8) && *input &&
           sample_read(X4B(base, 0x6cf1538), config, 8) && *config;
}

/* ---- Held at the session's values ---- */

/* The session's value of each option, held: one turned over in X4's options menu is put back as soon as X4's
 * UI has run (pres_ui_move) and before every step's receipt and replay. Not held: the response curve's
 * points. */
static const char *const pstk_held_names[] = {
        "Auto roll",           "Stop ship in menus", "Aim assist",          "Aim assist",
        "Aim assist",          "Aim assist",         "Aim assist",          "Aim assist",
        "Aim assist",          "Aim assist",         "Collision avoidance", "Toggle boost",
        "Shoot at the cursor", "Throttle axis",      "Inverted steering",   "Inverted steering",
        "Yaw into roll",       "Yaw into roll",      "Yaw into roll",       "Yaw into roll",
        "Control settings",    "Control settings",   "Control settings",    "Control settings",
        "Control settings",    "Control settings",   "Aim assist",          "Aim assist"};
_Static_assert(PSTK_COUNT(pstk_options) + PSTK_COUNT(pstk_input_fields) + PSTK_COUNT(pstk_config_fields) ==
                       PSTK_HELD,
               "PSTK_HELD: a held setting per option, input field and configuration field");
_Static_assert(sizeof(pstk_held_names) / sizeof(*pstk_held_names) == PSTK_HELD, "a name per held setting");
static unsigned char pstk_held_values[PSTK_HELD][8];
static int pstk_held_set;
static volatile LONG64 pstk_held_back; /* values put back */
static const char *pstk_held_last = "-"; /* the last one's name */
static unsigned pstk_held_field(unsigned char *base, unsigned char *input, unsigned char *config, unsigned i,
                                unsigned char **at) {
    if (i < PSTK_COUNT(pstk_options)) {
        *at = (unsigned char *)X4B(base, pstk_options[i]);
        return 1;
    }
    i -= PSTK_COUNT(pstk_options);
    if (i < PSTK_COUNT(pstk_input_fields)) {
        *at = input + pstk_input_fields[i];
        return 1;
    }
    i -= PSTK_COUNT(pstk_input_fields);
    *at = config + pstk_config_fields[i].offset;
    return pstk_config_fields[i].size;
}
static void pstk_settings_hold(unsigned char *base) {
    unsigned char *input, *config, *at, now[8];
    if (!pstk_settings_objects(base, &input, &config)) {
        return;
    }
    for (unsigned i = 0; i < PSTK_HELD; i++) {
        const unsigned size = pstk_held_field(base, input, config, i, &at);
        if (!sample_read(at, now, size)) {
            if (!pstk_held_set) {
                return;
            }
            continue;
        }
        if (!pstk_held_set) {
            memcpy(pstk_held_values[i], now, size);
        } else if (memcmp(pstk_held_values[i], now, size)) {
            memcpy(at, pstk_held_values[i], size);
            pstk_held_last = pstk_held_names[i];
            InterlockedIncrement64(&pstk_held_back);
        }
    }
    pstk_held_set = 1;
}
/* X4's UI has run in this frame (pres_ui_move): what its options menu changed goes back before anything else
 * reads it. */
static void pstk_settings_after_ui(void) {
    if (pnat_is_live() && pnat_mode == PNAT_MODE_STOCK && pstk_held_set) {
        pstk_settings_hold(pnat_base);
    }
}
/* Test only (gate.pilot_settings_poke): turn held setting i over on this client, as a menu would; its name,
 * NULL past the last. */
static const char *pstk_settings_poke(unsigned i) {
    unsigned char *input, *config, *at;
    if (i >= PSTK_HELD || !pstk_held_set || !pnat_is_live() ||
        !pstk_settings_objects(pnat_base, &input, &config)) {
        return NULL;
    }
    pstk_held_field(pnat_base, input, config, i, &at);
    at[0] ^= 1;
    return pstk_held_names[i];
}

/* ---- The receipt's fingerprint ---- */

/* The receipt's fingerprint of the options and the response curve; 0 when one cannot be read. */
static uint64_t pstk_settings_using(unsigned char *base) {
    unsigned char *input, *config, bytes[64];
    unsigned n = 0;
    uint64_t h = 0xcbf29ce484222325ULL;
    for (unsigned i = 0; i < PSTK_COUNT(pstk_options); i++) {
        if (!sample_read(X4B(base, pstk_options[i]), &bytes[n++], 1)) {
            return 0;
        }
    }
    if (!pstk_settings_objects(base, &input, &config)) {
        return 0;
    }
    for (unsigned i = 0; i < PSTK_COUNT(pstk_input_fields); i++) {
        if (!sample_read(input + pstk_input_fields[i], &bytes[n++], 1)) {
            return 0;
        }
    }
    h = pstk_fnv(bytes, n, h);
    for (unsigned i = 0; i < PSTK_COUNT(pstk_config_fields); i++) {
        if (!sample_read(config + pstk_config_fields[i].offset, bytes, pstk_config_fields[i].size)) {
            return 0;
        }
        h = pstk_fnv(bytes, pstk_config_fields[i].size, h);
    }
    static const float samples[] = {0.0f, 0.1f, 0.25f, 0.5f, 0.75f, 1.0f};
    for (unsigned i = 0; pstk_fn.curve && i < PSTK_COUNT(samples); i++) {
        float y = pstk_fn.curve(config + 8, samples[i]);
        h = pstk_fnv((const unsigned char *)&y, 4, h);
    }
    return h | 1u;
}
