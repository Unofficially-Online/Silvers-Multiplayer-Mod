/* UI build, part: the record reader in the probe's frame:
 * numbers and bytes, the arena, strings, tagged components, the stock UI's arrays rebuilt. */

/* ---- The record reader (the probe's frame, every client) ---- */

/* Little-endian numbers and bytes out of the record. */
static unsigned uibuild_g8(uibuild_reader *r) {
    if (r->why) {
        return 0;
    }
    if (r->at >= r->n) {
        r->why = "truncated";
        return 0;
    }
    return r->b[r->at++];
}
static unsigned uibuild_g16(uibuild_reader *r) {
    unsigned a = uibuild_g8(r);
    return a | uibuild_g8(r) << 8;
}
static uint32_t uibuild_g32(uibuild_reader *r) {
    uint32_t v = 0;
    for (unsigned i = 0; i < 4; i++) {
        v |= (uint32_t)uibuild_g8(r) << (8 * i);
    }
    return v;
}
static uint64_t uibuild_g64(uibuild_reader *r) {
    uint64_t v = 0;
    for (unsigned i = 0; i < 8; i++) {
        v |= (uint64_t)uibuild_g8(r) << (8 * i);
    }
    return v;
}
static void uibuild_gbytes(uibuild_reader *r, void *out, unsigned n) {
    if (r->why) {
        return;
    }
    if (n > r->n - r->at) {
        r->why = "truncated";
        return;
    }
    if (out) {
        memcpy(out, r->b + r->at, n);
    }
    r->at += n;
}
/* n zeroed bytes of the arena at the run; the check pass only walks. */
static void *uibuild_alloc(uibuild_reader *r, size_t n) {
    size_t need = (n + 15) & ~(size_t)15;
    if (r->why) {
        return NULL;
    }
    if (!r->run) {
        return uibuild_arena; /* the check pass only walks */
    }
    if (need > sizeof(uibuild_arena) - uibuild_arena_used) {
        r->why = "arena";
        return NULL;
    }
    void *p = uibuild_arena + uibuild_arena_used;
    uibuild_arena_used += (unsigned)need;
    memset(p, 0, n);
    return p;
}
/* A string argument, from the batch's pool. */
static const char *uibuild_gstring(uibuild_reader *r, int nullable) {
    unsigned tag = uibuild_g8(r);
    uibuild_rx *x = r->rx;
    if (r->why) {
        return NULL;
    }
    if (tag == UIBUILD_STR_NULL) {
        if (!nullable) {
            r->why = "string";
        }
        return NULL;
    }
    if (tag == UIBUILD_STR_NEW) {
        unsigned length = uibuild_g8(r);
        if (r->why || length > r->n - r->at || x->strings >= uibuild_strings_limit() ||
            x->pool_length + length + 1 > sizeof(x->pool)) {
            if (!r->why) {
                r->why = "string";
            }
            return NULL;
        }
        x->string_at[x->strings++] = x->pool_length;
        memcpy(x->pool + x->pool_length, r->b + r->at, length);
        x->pool[x->pool_length + length] = 0;
        const char *s = x->pool + x->pool_length;
        x->pool_length += length + 1;
        r->at += length;
        return s;
    }
    if (tag == UIBUILD_STR_WIDE && uibuild_stream.enabled) {
        tag = uibuild_g16(r);
        if (r->why) {
            return NULL;
        }
    }
    if (tag >= x->strings) {
        r->why = "string";
        return NULL;
    }
    return x->pool + x->string_at[tag];
}
/* A tagged component: 1 resolved (or zero, or an earlier answer), 0 the record cannot run (gone, or what it
 * depends on did not happen; the same on every client), -1 stop (the identities differ). */
static int uibuild_gcomponent(uibuild_reader *r, unsigned record, uint64_t *out, int *gone) {
    unsigned tag = uibuild_g8(r);
    *out = 0;
    if (r->why) {
        return 0;
    }
    if (tag == UIBUILD_REF_ZERO) {
        return 1;
    }
    if (tag == UIBUILD_REF_RESULT) {
        unsigned j = uibuild_g8(r);
        if (!r->why && j >= record) {
            r->why = "reference";
        }
        if (r->why || !r->run) {
            return 0;
        }
        *out = r->rx->ran[j] == 1 ? r->rx->results[j] : 0;
        if (!*out) {
            *gone = 2;
        }
        return 1;
    }
    if (tag != UIBUILD_REF_ID) {
        r->why = "tag";
        return 0;
    }
    unsigned char ref[UIREP_REF];
    uibuild_gbytes(r, ref, UIREP_REF);
    if (r->why || !r->run) {
        return 0;
    }
    unsigned char *component = NULL;
    int resolved = uirep_resolve(ref, out, &component);
    if (resolved < 0) {
        return -1;
    }
    if (!resolved) {
        *gone = 1;
        *out = 0;
    }
    return 1;
}
/* The stock UI's arrays, rebuilt in the arena. */
static void *uibuild_gmacro2(uibuild_reader *r, uint32_t *count) {
    unsigned n = uibuild_g16(r);
    uibuild_macro2 *a = n ? uibuild_alloc(r, sizeof(*a) * n) : NULL;
    *count = n;
    for (unsigned i = 0; i < n && !r->why; i++) {
        uibuild_macro2 e;
        memset(&e, 0, sizeof(e));
        e.macro = uibuild_gstring(r, 1);
        e.type = uibuild_gstring(r, 1);
        e.slot = uibuild_g32(r);
        e.optional = (unsigned char)uibuild_g8(r);
        e.setting.ammo = uibuild_gstring(r, 1);
        e.setting.mode = uibuild_gstring(r, 1);
        if (r->run && a) {
            a[i] = e;
        }
    }
    return r->run ? a : NULL;
}
static void *uibuild_ggroup2(uibuild_reader *r, uint32_t *count) {
    unsigned n = uibuild_g16(r);
    uibuild_group2 *a = n ? uibuild_alloc(r, sizeof(*a) * n) : NULL;
    *count = n;
    for (unsigned i = 0; i < n && !r->why; i++) {
        uibuild_group2 e;
        memset(&e, 0, sizeof(e));
        e.macro = uibuild_gstring(r, 1);
        e.path = uibuild_gstring(r, 1);
        e.group = uibuild_gstring(r, 1);
        e.count = uibuild_g32(r);
        e.optional = (unsigned char)uibuild_g8(r);
        e.setting.ammo = uibuild_gstring(r, 1);
        e.setting.mode = uibuild_gstring(r, 1);
        if (r->run && a) {
            a[i] = e;
        }
    }
    return r->run ? a : NULL;
}
static void *uibuild_gammo(uibuild_reader *r, uint32_t *count) {
    unsigned n = uibuild_g16(r);
    uibuild_ammo *a = n ? uibuild_alloc(r, sizeof(*a) * n) : NULL;
    *count = n;
    for (unsigned i = 0; i < n && !r->why; i++) {
        uibuild_ammo e;
        memset(&e, 0, sizeof(e));
        e.macro = uibuild_gstring(r, 1);
        e.amount = uibuild_g32(r);
        e.optional = (unsigned char)uibuild_g8(r);
        if (r->run && a) {
            a[i] = e;
        }
    }
    return r->run ? a : NULL;
}
static void *uibuild_gxfer2(uibuild_reader *r, uint32_t *count) {
    unsigned n = uibuild_g16(r);
    uibuild_xfer2 *a = n ? uibuild_alloc(r, sizeof(*a) * n) : NULL;
    *count = n;
    for (unsigned i = 0; i < n && !r->why; i++) {
        uibuild_xfer2 e;
        memset(&e, 0, sizeof(e));
        e.role = uibuild_gstring(r, 1);
        e.seed = uibuild_g64(r);
        e.amount = uibuild_g32(r);
        e.price = (int64_t)uibuild_g64(r);
        if (r->run && a) {
            a[i] = e;
        }
    }
    return r->run ? a : NULL;
}
static void *uibuild_gtypeids(uibuild_reader *r, uint32_t *count) {
    unsigned n = uibuild_g16(r);
    uibuild_typeid *a = n ? uibuild_alloc(r, sizeof(*a) * n) : NULL;
    *count = n;
    for (unsigned i = 0; i < n && !r->why; i++) {
        uibuild_typeid e;
        memset(&e, 0, sizeof(e));
        e.id = (int32_t)uibuild_g32(r);
        e.type = uibuild_gstring(r, 1);
        if (r->run && a) {
            a[i] = e;
        }
    }
    return r->run ? a : NULL;
}
