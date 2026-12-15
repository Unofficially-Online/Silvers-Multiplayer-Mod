/* UI build, part: the record writer: bytes and numbers, strings and their pool, stock structs,
 * tagged components, counts, the stock UI's arrays and the loadout. */

/* ---- The record writer ---- */

/* Bytes, then little-endian numbers, into the record. */
static void uibuild_put(uibuild_writer *w, const void *data, unsigned n) {
    if (w->why) {
        return;
    }
    if (n > w->capacity - w->n) {
        w->why = "too_long";
        return;
    }
    memcpy(w->b + w->n, data, n);
    w->n += n;
}
static void uibuild_u8(uibuild_writer *w, unsigned v) {
    unsigned char b = (unsigned char)v;
    uibuild_put(w, &b, 1);
}
static void uibuild_u16(uibuild_writer *w, unsigned v) {
    unsigned char b[2] = {(unsigned char)v, (unsigned char)(v >> 8)};
    uibuild_put(w, b, 2);
}
static void uibuild_u32(uibuild_writer *w, uint32_t v) {
    unsigned char b[4];
    for (unsigned i = 0; i < 4; i++) {
        b[i] = (unsigned char)(v >> (8 * i));
    }
    uibuild_put(w, b, 4);
}
static void uibuild_u64(uibuild_writer *w, uint64_t v) {
    unsigned char b[8];
    for (unsigned i = 0; i < 8; i++) {
        b[i] = (unsigned char)(v >> (8 * i));
    }
    uibuild_put(w, b, 8);
}
/* A C string of the call, read through read_local a byte at a time where a chunk fails, kept once per
 * batch. */
static int uibuild_read_string(const char *s, char *out, unsigned *length) {
    unsigned n = 0;
    while (n <= UIBUILD_STRING_MAX) {
        char chunk[32];
        unsigned take = 32;
        if (!read_local(s + n, chunk, take)) {
            take = 1;
            if (!read_local(s + n, chunk, 1)) {
                return 0;
            }
        }
        for (unsigned i = 0; i < take; i++) {
            if (!chunk[i]) {
                *length = n;
                return 1;
            }
            if (n >= UIBUILD_STRING_MAX) {
                return 0;
            }
            out[n++] = chunk[i];
        }
    }
    return 0;
}
/* A string argument: a new literal, NULL, or the index of an earlier literal of the batch. */
static void uibuild_string(uibuild_writer *w, const char *s, int nullable) {
    if (w->why) {
        return;
    }
    if (!s) {
        if (nullable) {
            uibuild_u8(w, UIBUILD_STR_NULL);
        } else {
            w->why = "string";
        }
        return;
    }
    char text[UIBUILD_STRING_MAX + 1];
    unsigned length = 0;
    if (!uibuild_read_string(s, text, &length)) {
        w->why = "string";
        return;
    }
    for (unsigned i = 0; i < w->strings; i++) {
        const char *known = w->pool + w->string_at[i];
        if (strlen(known) == length && !memcmp(known, text, length)) {
            if (i < UIBUILD_STR_WIDE) {
                uibuild_u8(w, i);
            } else {
                uibuild_u8(w, UIBUILD_STR_WIDE);
                uibuild_u16(w, i);
            }   /* long only (the limit) */
            return;
        }
    }
    if (w->strings >= uibuild_strings_limit() || w->pool_length + length + 1 > uibuild_batch_limit()) {
        w->why = "strings";
        return;
    }
    w->string_at[w->strings++] = w->pool_length;
    memcpy(w->pool + w->pool_length, text, length);
    w->pool[w->pool_length + length] = 0;
    w->pool_length += length + 1;
    uibuild_u8(w, UIBUILD_STR_NEW);
    uibuild_u8(w, length);
    uibuild_put(w, text, length);
}
/* A stock struct the call passes, read whole. */
static int uibuild_read(const void *p, void *out, size_t n, uibuild_writer *w) {
    if (w->why) {
        return 0;
    }
    if (!p || !read_local(p, out, n)) {
        w->why = "memory";
        return 0;
    }
    return 1;
}
/* A component argument, tagged: zero, or its runtime ID with its portable check. */
static void uibuild_component(uibuild_writer *w, uint64_t id, int optional) {
    if (!id) {
        if (optional) {
            uibuild_u8(w, UIBUILD_REF_ZERO);
        } else {
            w->why = "unmapped";
        }
        return;
    }
    if (!uirep_component(id) || !uirep_check_of(id)) {
        w->why = "unmapped";
        return;
    }
    unsigned char ref[UIREP_REF];
    uirep_put_ref(ref, id);
    uibuild_u8(w, UIBUILD_REF_ID);
    uibuild_put(w, ref, UIREP_REF);
}
/* An array's count, refused over UIBUILD_ARRAY_MAX. */
static unsigned uibuild_count(uint64_t value, uibuild_writer *w) {
    if ((uint32_t)value > UIBUILD_ARRAY_MAX) {
        if (!w->why) {
            w->why = "array";
        }
        return 0;
    }
    return (uint32_t)value;
}
/* The stock UI's arrays and the loadout, field by field. */
static void uibuild_macro2_out(uibuild_writer *w, const uibuild_macro2 *array, uint32_t n) {
    uibuild_u16(w, uibuild_count(n, w));
    for (uint32_t i = 0; i < n && !w->why; i++) {
        uibuild_macro2 e;
        if (!uibuild_read(array + i, &e, sizeof(e), w)) {
            return;
        }
        uibuild_string(w, e.macro, 1);
        uibuild_string(w, e.type, 1);
        uibuild_u32(w, (uint32_t)e.slot);
        uibuild_u8(w, e.optional);
        uibuild_string(w, e.setting.ammo, 1);
        uibuild_string(w, e.setting.mode, 1);
        if ((uint64_t)e.slot > 0xffffffffu) {
            w->why = "slot";
        }
    }
}
static void uibuild_group2_out(uibuild_writer *w, const uibuild_group2 *array, uint32_t n) {
    uibuild_u16(w, uibuild_count(n, w));
    for (uint32_t i = 0; i < n && !w->why; i++) {
        uibuild_group2 e;
        if (!uibuild_read(array + i, &e, sizeof(e), w)) {
            return;
        }
        uibuild_string(w, e.macro, 1);
        uibuild_string(w, e.path, 1);
        uibuild_string(w, e.group, 1);
        uibuild_u32(w, e.count);
        uibuild_u8(w, e.optional);
        uibuild_string(w, e.setting.ammo, 1);
        uibuild_string(w, e.setting.mode, 1);
    }
}
static void uibuild_ammo_out(uibuild_writer *w, const uibuild_ammo *array, uint32_t n) {
    uibuild_u16(w, uibuild_count(n, w));
    for (uint32_t i = 0; i < n && !w->why; i++) {
        uibuild_ammo e;
        if (!uibuild_read(array + i, &e, sizeof(e), w)) {
            return;
        }
        uibuild_string(w, e.macro, 1);
        uibuild_u32(w, e.amount);
        uibuild_u8(w, e.optional);
    }
}
static void uibuild_loadout_out(uibuild_writer *w, const void *p) {
    uibuild_loadout2 l;
    if (!uibuild_read(p, &l, sizeof(l), w)) {
        return;
    }
    uibuild_macro2_out(w, l.weapons, l.nweapons);
    uibuild_macro2_out(w, l.turrets, l.nturrets);
    uibuild_macro2_out(w, l.shields, l.nshields);
    uibuild_macro2_out(w, l.engines, l.nengines);
    uibuild_group2_out(w, l.turretgroups, l.nturretgroups);
    uibuild_group2_out(w, l.shieldgroups, l.nshieldgroups);
    uibuild_ammo_out(w, l.ammo, l.nammo);
    uibuild_ammo_out(w, l.units, l.nunits);
    uibuild_u16(w, uibuild_count(l.nsoftware, w));
    for (uint32_t i = 0; i < l.nsoftware && !w->why; i++) {
        uibuild_software e;
        if (uibuild_read(l.software + i, &e, sizeof(e), w)) {
            uibuild_string(w, e.ware, 1);
        }
    }
    uibuild_string(w, l.thruster.macro, 1);
    uibuild_u8(w, l.thruster.optional);
    uibuild_u16(w, uibuild_count(l.ncrew, w));
    for (uint32_t i = 0; i < l.ncrew && !w->why; i++) {
        uibuild_crewdata e;
        if (!uibuild_read(l.crew + i, &e, sizeof(e), w)) {
            return;
        }
        uibuild_string(w, e.role, 1);
        uibuild_u32(w, e.count);
        uibuild_u8(w, e.optional);
    }
    uibuild_u8(w, l.hascrewexperience);
}
static void uibuild_xfer2_out(uibuild_writer *w, const uibuild_xfer2 *array, uint32_t n) {
    uibuild_u16(w, uibuild_count(n, w));
    for (uint32_t i = 0; i < n && !w->why; i++) {
        uibuild_xfer2 e;
        if (!uibuild_read(array + i, &e, sizeof(e), w)) {
            return;
        }
        uibuild_string(w, e.role, 1);
        uibuild_u64(w, e.seed);
        uibuild_u32(w, e.amount);
        uibuild_u64(w, (uint64_t)e.price);
    }
}
static void uibuild_typeids_out(uibuild_writer *w, const uibuild_typeid *array, uint32_t n) {
    uibuild_u16(w, uibuild_count(n, w));
    for (uint32_t i = 0; i < n && !w->why; i++) {
        uibuild_typeid e;
        if (!uibuild_read(array + i, &e, sizeof(e), w)) {
            return;
        }
        uibuild_u32(w, (uint32_t)e.id);
        uibuild_string(w, e.type, 1);
    }
}
