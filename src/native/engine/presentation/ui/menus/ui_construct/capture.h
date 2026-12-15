/* UI construct, part: the capture of the confirm claim's 'Q' argument: the holomap's sequence
 * as one record, each entry's loadout and transform; a scripted plan's record. */

/* ---- Capture: the holomap's sequence as one record, the claim's 'Q' ---- */

/* One entry's loadout, as X4's converter makes it, into the record. */
static void uicons_loadout_out(uibuild_writer *w, uint64_t holomap, size_t idx) {
    uicons_counts1 c;
    memset(&c, 0, sizeof(c));
    if (!uicons_fn.counts || !uicons_fn.loadout) {
        w->why = "loadout";
        return;
    }
    uicons_fn.counts(&c, holomap, idx, 0, 0);
    const uint32_t *n = &c.nweapons;
    for (unsigned k = 0; k < 9; k++) {
        if (n[k] > UIBUILD_ARRAY_MAX) {
            w->why = "array";
            return;
        }
    }
    uicons_loadout1 l;
    memset(&l, 0, sizeof(l));
    l.weapons = uicons_cap_macro[0];
    l.nweapons = c.nweapons;
    l.turrets = uicons_cap_macro[1];
    l.nturrets = c.nturrets;
    l.shields = uicons_cap_macro[2];
    l.nshields = c.nshields;
    l.engines = uicons_cap_macro[3];
    l.nengines = c.nengines;
    l.turretgroups = uicons_cap_group[0];
    l.nturretgroups = c.nturretgroups;
    l.shieldgroups = uicons_cap_group[1];
    l.nshieldgroups = c.nshieldgroups;
    l.ammo = uicons_cap_ammo[0];
    l.nammo = c.nammo;
    l.units = uicons_cap_ammo[1];
    l.nunits = c.nunits;
    l.software = uicons_cap_software;
    l.nsoftware = c.nsoftware;
    memset(uicons_cap_macro, 0, sizeof(uicons_cap_macro));
    memset(uicons_cap_group, 0, sizeof(uicons_cap_group));
    memset(uicons_cap_ammo, 0, sizeof(uicons_cap_ammo));
    memset(uicons_cap_software, 0, sizeof(uicons_cap_software));
    uicons_fn.loadout(&l, holomap, idx, 0, 0);
    const uicons_macro1 *m[4] = {l.weapons, l.turrets, l.shields, l.engines};
    uint32_t mn[4] = {l.nweapons, l.nturrets, l.nshields, l.nengines};
    for (unsigned k = 0; k < 4 && !w->why; k++) {
        uibuild_u16(w, uibuild_count(mn[k], w));
        for (uint32_t e = 0; e < mn[k] && !w->why; e++) {
            uibuild_string(w, m[k][e].macro, 1);
            uibuild_string(w, m[k][e].type, 1);
            if ((uint64_t)m[k][e].slot > 0xffffffffu) {
                w->why = "slot";
            }
            uibuild_u32(w, (uint32_t)m[k][e].slot);
            uibuild_u8(w, m[k][e].optional);
        }
    }
    const uicons_group1 *g[2] = {l.turretgroups, l.shieldgroups};
    uint32_t gn[2] = {l.nturretgroups, l.nshieldgroups};
    for (unsigned k = 0; k < 2 && !w->why; k++) {
        uibuild_u16(w, uibuild_count(gn[k], w));
        for (uint32_t e = 0; e < gn[k] && !w->why; e++) {
            uibuild_string(w, g[k][e].macro, 1);
            uibuild_string(w, g[k][e].path, 1);
            uibuild_string(w, g[k][e].group, 1);
            uibuild_u32(w, g[k][e].count);
            uibuild_u8(w, g[k][e].optional);
        }
    }
    uibuild_ammo_out(w, l.ammo, l.nammo);
    uibuild_ammo_out(w, l.units, l.nunits);
    uibuild_u16(w, uibuild_count(l.nsoftware, w));
    for (uint32_t e = 0; e < l.nsoftware && !w->why; e++) {
        uibuild_string(w, l.software[e].ware, 1);
    }
    uibuild_string(w, l.thruster.macro, 1);
    uibuild_u8(w, l.thruster.optional);
}
/* A transform as a mask of its nonzero words and those words. */
static void uicons_transform_out(uibuild_writer *w, const uint32_t t[16]) {
    unsigned mask = 0;
    for (unsigned i = 0; i < 16; i++) {
        if (t[i]) {
            mask |= 1u << i;
        }
    }
    uibuild_u16(w, mask);
    for (unsigned i = 0; i < 16; i++) {
        if (t[i]) {
            uibuild_u32(w, t[i]);
        }
    }
}
/* The head every plan record starts with: the station's base (planned sequence) and plot as they are now. */
static unsigned char *uicons_head_out(uibuild_writer *w, uint64_t container) {
    unsigned char *object = uirep_component(container);
    if (!object) {
        w->why = "unmapped";
        return NULL;
    }
    if (!uicons_is(object, UICONS_IS_CLASS_SLOT, UICONS_CLASS_CONTAINER)) {
        w->why = "container";
        return NULL;
    }
    uint32_t plot[6];
    uicons_plot(container, plot);
    uibuild_u8(w, UICONS_PLAN_VERSION);
    uibuild_u64(w, uicons_fingerprint(uicons_planned(object)));
    for (unsigned i = 0; i < 6; i++) {
        uibuild_u32(w, plot[i]);
    }
    return object;
}
/* The confirm's whole sequence into the record; w->why says why when it is refused. */
static void uicons_plan_out(uibuild_writer *w, uint64_t container, uint64_t holomap) {
    if (w->why) {
        return;
    }
    if (!uicons_ready) {
        w->why = "plan_off";
        return;
    }
    unsigned char *object = uicons_head_out(w, container);
    if (!object) {
        return;
    }
    unsigned char *map = uicons_fn.holomap ? uicons_fn.holomap(holomap) : NULL,
                  *behavior = map ? uicons_ptr(map + UICONS_BEHAVIOR) : NULL;
    if (!behavior ||
        !((unsigned char (*)(void *, unsigned))(*(void ***)behavior)[UICONS_BEHAVIOR_KIND])(behavior, 2)) {
        w->why = "holomap";
        return;
    }
    void *sequence = uicons_ptr(behavior + UICONS_BEHAVIOR_SEQUENCE), *planned = uicons_planned(object);
    size_t count = 0;
    void **entries = uicons_entries(sequence, &count);
    if (!sequence || !entries) {
        w->why = "sequence";
        return;
    }
    if (count > uicons_entries_limit()) {
        w->why = "entries";
        return;
    }
    uint32_t bookmark = 0;
    unsigned char flag = 0;
    if (!read_local((unsigned char *)sequence + 0x30, &bookmark, 4) ||
        !read_local((unsigned char *)sequence + 0x34, &flag, 1)) {
        w->why = "sequence";
        return;
    }
    uibuild_u32(w, bookmark);
    uibuild_u8(w, flag);
    uibuild_u16(w, (unsigned)count);
    for (size_t i = 0; i < count && !w->why; i++) {
        unsigned char *e = uicons_ptr(entries + i);
        uint64_t id = 0;
        uint32_t t[16];
        unsigned char flags[3];
        char name[UIBUILD_STRING_MAX + 1];
        unsigned n = 0;
        if (!e || !read_local(e + UICONS_E_ID, &id, 8) || !read_local(e + UICONS_E_TRANSFORM, t, 64) ||
            !read_local(e + UICONS_E_FIXED, flags, 3)) {
            w->why = "memory";
            return;
        }
        void *macro = uicons_ptr(e + UICONS_E_MACRO), *conn = uicons_ptr(e + UICONS_E_CONNECTION),
             *pred = uicons_ptr(e + UICONS_E_PRED), *pred_conn = uicons_ptr(e + UICONS_E_PRED_CONNECTION);
        uibuild_u64(w, uicons_known_id(planned, id)
                               ? id
                               : 0);   /* an entry new to the station: every client draws its ID */
        /* each name must find the same object again (the lookup the apply makes) */
        if (!uicons_macro_name(macro, name, &n) || uicons_macro(name, n) != macro) {
            w->why = "macro";
            return;
        }
        uibuild_string(w, name, 0);
        if (conn) {
            if (!uicons_connection_name(conn, name, &n) || uicons_connection(macro, name, n) != conn) {
                w->why = "connection";
                return;
            }
            uibuild_string(w, name, 0);
        } else {
            uibuild_string(w, NULL, 1);
        }
        unsigned p = pred ? uicons_index_of(entries, count, pred) : UICONS_NONE;
        if (pred && (p == UICONS_NONE || p >= i)) {
            w->why = "order";
            return;
        }   /* a predecessor is built earlier */
        uibuild_u16(w, p);
        if (pred_conn) {
            void *pmacro = pred ? uicons_ptr((unsigned char *)pred + UICONS_E_MACRO) : NULL;
            if (!uicons_connection_name(pred_conn, name, &n) ||
                uicons_connection(pmacro, name, n) != pred_conn) {
                w->why = "connection";
                return;
            }
            uibuild_string(w, name, 0);
        } else {
            uibuild_string(w, NULL, 1);
        }
        uicons_transform_out(w, t);
        int loadout = uicons_fn.upgrade_empty && !uicons_fn.upgrade_empty(e + UICONS_E_UPGRADE);
        uibuild_u8(w, (flags[0] ? UICONS_F_FIXED : 0) | (flags[1] ? UICONS_F_FLAG : 0) |
                              (flags[2] ? UICONS_F_BOOKMARK : 0) | (loadout ? UICONS_F_LOADOUT : 0));
        if (loadout) {
            uicons_loadout_out(w, holomap, i);
        }
    }
}
/* A plan from a script's text, native_gate_ui_build_script 'plan':
 * "macro,connection,pred,predconnection,x,y,z;..." with '-' for none and the identity rotation. The same
 * record the capture makes, without a construction map. */
static void uicons_spec_out(uibuild_writer *w, uint64_t container, const char *spec) {
    if (w->why) {
        return;
    }
    if (!uicons_ready) {
        w->why = "plan_off";
        return;
    }
    if (!uicons_head_out(w, container)) {
        return;
    }
    static char text[UICONS_SPEC_MAX];
    size_t length = strlen(spec);
    if (length >= sizeof(text)) {
        w->why = "spec";
        return;
    }
    memcpy(text, spec, length + 1);
    static char *rows[UICONS_ENTRIES_CAP];
    unsigned count = 0;
    const unsigned limit = uicons_entries_limit();
    for (char *s = text; s && *s;) {
        if (count >= limit) {
            w->why = "entries";
            return;
        }
        rows[count++] = s;
        char *semi = strchr(s, ';');
        if (semi) {
            *semi = 0;
            s = semi + 1;
        } else {
            s = NULL;
        }
    }
    uibuild_u32(w, 0);
    uibuild_u8(w, 0);
    uibuild_u16(w, count);
    static void *macros[UICONS_ENTRIES_CAP];
    for (unsigned i = 0; i < count && !w->why; i++) {
        char *f[7];
        unsigned nf = 0;
        for (char *s = rows[i]; s && nf < 7;) {
            f[nf++] = s;
            char *comma = strchr(s, ',');
            if (comma) {
                *comma = 0;
                s = comma + 1;
            } else {
                s = NULL;
            }
        }
        if (nf != 7) {
            w->why = "spec";
            return;
        }
        unsigned n = (unsigned)strlen(f[0]);
        macros[i] = uicons_macro(f[0], n);
        if (!macros[i]) {
            w->why = "macro";
            return;
        }
        uibuild_u64(w, 0);
        uibuild_string(w, f[0], 0);
        int has_conn = strcmp(f[1], "-") != 0;
        if (has_conn && !uicons_connection(macros[i], f[1], (unsigned)strlen(f[1]))) {
            w->why = "connection";
            return;
        }
        uibuild_string(w, has_conn ? f[1] : NULL, 1);
        unsigned pred = strcmp(f[2], "-") ? (unsigned)strtoul(f[2], NULL, 10) : UICONS_NONE;
        if (pred != UICONS_NONE && pred >= i) {
            w->why = "order";
            return;
        }
        uibuild_u16(w, pred);
        int has_pc = strcmp(f[3], "-") != 0;
        if (has_pc &&
            (pred == UICONS_NONE || !uicons_connection(macros[pred], f[3], (unsigned)strlen(f[3])))) {
            w->why = "connection";
            return;
        }
        uibuild_string(w, has_pc ? f[3] : NULL, 1);
        float v[16] = {0};
        v[0] = strtof(f[4], NULL);
        v[1] = strtof(f[5], NULL);
        v[2] = strtof(f[6], NULL);
        v[4] = v[9] = v[14] = 1.0f;   /* position, w 0, identity rows */
        uint32_t t[16];
        memcpy(t, v, 64);
        uicons_transform_out(w, t);
        uibuild_u8(w, 0);
    }
}
