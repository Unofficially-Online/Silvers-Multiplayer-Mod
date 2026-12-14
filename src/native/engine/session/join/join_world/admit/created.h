/* Join world part: KEYS, SHIELD and the joiner's created identities. Included by session/join/join_world.h
 * only. */

/* ---- KEYS and SHIELD ---- */

#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/admit/created_paths.rs */
/* KEYS into the joiner's own tables (armed before its load, empty until its first admitted frame). */
static int join_admit_keys(const join_tables *s) {
    unsigned rows = 0, actor_rows = 0;
    for (uint32_t i = 0; i < s->nkeys; i++) {
        const join_key_rec *k = &s->keys[i];
        int r = -2;
        switch (k->table) {
            case JOIN_KEYS_ATTENTION_ALL:
                if (attention_all_armed) {
                    r = attention_all_first_call(k->key);
                }
                break;
            case JOIN_KEYS_NAV_PROBE:
                if (nav_probe_armed) {
                    r = nav_first_call(nav_probe_table, &nav_probe_count, k->key);
                }
                break;
            case JOIN_KEYS_NAV_PARAMS:
                if (nav_params_armed) {
                    r = nav_first_call(nav_params_table, &nav_params_count, k->key);
                }
                break;
            default: {
                /* a fixture actor by its index and saved ID: the joiner binds the same actor there at T */
                unsigned a = k->actor - 1u, *flag = k->table == JOIN_KEYS_NAV_ACTOR
                                                            ? &nav_initialized[a]
                                                            : &attention_initialized[a];
                if (!snapshot_configured || a >= 12 || snapshot_actors[a].saved != k->key) {
                    ++join_rx.keys_actor;
                    join_world_row(&actor_rows, "keys side=session table=%u actor=%u key=%016llx why=actor",
                                   k->table, k->actor, (unsigned long long)k->key);
                    continue;
                }
                r = *flag ? 0 : 1;
                *flag = 1;
                break;
            }
        }
        if (r == -2) {
            ++join_rx.keys_unarmed;
            join_world_row(&rows, "keys side=joiner table=%u key=%016llx why=unarmed", k->table,
                           (unsigned long long)k->key);
        } else if (r < 0) {
            ++join_rx.keys_full;
            join_world_row(&rows, "keys side=joiner table=%u key=%016llx why=full", k->table,
                           (unsigned long long)k->key);
        } else if (r) {
            ++join_rx.keys_applied[k->table];
#ifdef JW_PLANT_CPKEY
            ++join_rx.keys_applied[k->table];
#endif
        } else {
            ++join_rx.keys_known;
        }
    }
    return 1;
}
/* SHIELD: delay, rate and factor written where they differ; the modifiers' factors compared. A group several
 * records read is checked again after all writes. */
static int join_admit_shield(const join_tables *s, const join_tables *mine) {
    unsigned rows = 0;
    unsigned char *placed = s->nshield ? calloc(s->nshield, 1) : NULL;
    if (s->nshield && !placed) {
        return join_fail_rx(JOIN_WHY_CAPTURE, "memory");
    }
    for (uint32_t i = 0; i < s->nshield; i++) {
        const join_shield_rec *r = &s->shield[i];
        uint64_t runtime = join_runtime_of(mine, r->portable);
        unsigned char *object = join_object(runtime), *group = NULL;
        uint64_t value, changed, maximum;
        uint32_t count;
        int full;
        join_shield_rec now;
        if (!object) {
            ++join_rx.shield_missing;
            join_world_row(&rows, "shield side=session id=%016llx why=missing runtime=%llx",
                           (unsigned long long)r->portable, (unsigned long long)runtime);
            continue;
        }
        if (!join_shield_read(object, &group, &value, &changed, &maximum, &count, NULL, &full) || !group ||
            !join_shield_params(group, &now) ||
            (now.flags & JOIN_SHIELD_MODS_PRESENT) != (r->flags & JOIN_SHIELD_MODS_PRESENT)) {
            ++join_rx.shield_shape;
            join_world_row(&rows, "shield side=joiner id=%016llx why=shape group=%d mods=%u/%u",
                           (unsigned long long)r->portable, group != NULL,
                           now.flags & JOIN_SHIELD_MODS_PRESENT, r->flags & JOIN_SHIELD_MODS_PRESENT);
            continue;
        }
        int wrote = join_poke((uintptr_t)group + JOIN_SHIELD_DELAY, &r->delay, 8) |
                    join_poke((uintptr_t)group + JOIN_SHIELD_RATE, &r->rate, 4) |
                    join_poke((uintptr_t)group + JOIN_SHIELD_FACTOR, &r->factor, 4);
        if (wrote) {
            ++join_rx.shield_fixed;
#ifdef JW_PLANT_CPSHIELD
            ++join_rx.shield_fixed;
#endif
            join_world_row(
                    &rows,
                    "shield side=joiner id=%016llx why=fixed delay=%016llx/%016llx rate=%08x/%08x factor=%08x/%08x",
                    (unsigned long long)r->portable, (unsigned long long)now.delay,
                    (unsigned long long)r->delay, now.rate, r->rate, now.factor, r->factor);
        }
        if (memcmp(now.mods, r->mods, 12)) {
            ++join_rx.shield_mods;
            join_world_row(&rows, "shield side=joiner id=%016llx why=mods mods=%08x,%08x,%08x/%08x,%08x,%08x",
                           (unsigned long long)r->portable, now.mods[0], now.mods[1], now.mods[2], r->mods[0],
                           r->mods[1], r->mods[2]);
        }
        placed[i] = 1;
        ++join_rx.shield_applied;
    }
    for (uint32_t i = 0; i < s->nshield; i++) {
        if (!placed[i]) {
            continue;
        }
        const join_shield_rec *r = &s->shield[i];
        unsigned char *object = join_object(join_runtime_of(mine, r->portable)), *group = NULL;
        uint64_t value, changed, maximum;
        uint32_t count;
        int full;
        join_shield_rec now;
        if (!object || !join_shield_read(object, &group, &value, &changed, &maximum, &count, NULL, &full) ||
            !group || !join_shield_params(group, &now) || now.delay != r->delay || now.rate != r->rate ||
            now.factor != r->factor) {
            ++join_rx.shield_conflict;
#ifdef JW_PLANT_CPCONFLICT
            ++join_rx.shield_conflict;
#endif
            join_world_row(&rows, "shield side=joiner id=%016llx why=conflict",
                           (unsigned long long)r->portable);
        }
    }
    free(placed);
    return 1;
}
#endif /* X4MP_RUST_JOIN_WORLD */
#ifdef X4_RUST_BRIDGE
/* Keep the shape diagnostic in C. Before join_shield_params, its local flags are indeterminate. */
static int join_shield_match(unsigned char *object, const join_shield_rec *r, unsigned *rows,
                             unsigned char **matched, join_shield_rec *out) {
    unsigned char *group = NULL;
    uint64_t value, changed, maximum;
    uint32_t count;
    int full;
    join_shield_rec now;
    if (!join_shield_read(object, &group, &value, &changed, &maximum, &count, NULL, &full) || !group ||
        !join_shield_params(group, &now) ||
        (now.flags & JOIN_SHIELD_MODS_PRESENT) != (r->flags & JOIN_SHIELD_MODS_PRESENT)) {
        ++join_rx.shield_shape;
        join_world_row(rows, "shield side=joiner id=%016llx why=shape group=%d mods=%u/%u",
                       (unsigned long long)r->portable, group != NULL, now.flags & JOIN_SHIELD_MODS_PRESENT,
                       r->flags & JOIN_SHIELD_MODS_PRESENT);
        return 0;
    }
    now.portable = r->portable;
    *out = now;
    *matched = group;
    return 1;
}
#endif /* X4_RUST_BRIDGE */

/* ---- The joiner's extra created identities (diagnostic rows) ---- */

/* A created identity of the joiner's own that the package does not name: made by its load (loaded=0) or
 * loaded from the save without a session key (loaded=1, the import's unmapped set). */
typedef struct {
    uint64_t runtime, portable, root;
    unsigned char *object, *attach;
    uintptr_t vtable;
} join_extra_rec;
typedef struct {
    uint64_t root;
    uint32_t n, at;
} join_extra_group;
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/admit/created_paths.rs */
static int join_extra_root_cmp(const void *a, const void *b) {
    const join_extra_rec *x = a, *y = b;
    return x->root < y->root         ? -1
           : x->root > y->root       ? 1
           : x->runtime < y->runtime ? -1
                                     : x->runtime > y->runtime;
}
static int join_extra_group_cmp(const void *a, const void *b) { /* the largest first, then by root */
    const join_extra_group *x = a, *y = b;
    return x->n > y->n ? -1 : x->n < y->n ? 1 : x->root < y->root ? -1 : x->root > y->root;
}
/* A component's macro name, read as a bullet's; "-" when there is none. */
static const char *join_extra_macro(const unsigned char *object, char *out) {
    /* join_bullet_macro writes only the name's bytes */
    memset(out, 0, JOIN_BULLET_MACRO);
    return object && join_bullet_macro(object, out) ? out : "-";
}
/* Where the extra identities sit: each one's root is its highest ancestor that is extra too, its attach the
 * root's parent, an object the session has. Rows: the classes counted (created_classes) and the largest
 * groups by root (created_root), with both macros and the attach's key. */
/* The generated shell comes before this private record type. Its layout is checked against Rust. */
static void join_extra_rows(void *records, uint32_t n) {
    join_extra_rec *x = records;
    for (uint32_t i = 0; i < n; i++) {
        unsigned char *p = x[i].object, *parent = NULL;
        uint64_t root = x[i].runtime;
        for (unsigned guard = 0; p && guard < 64; guard++) {
            uint64_t id = 0;
            parent = NULL;
            if (!join_read(p + JOIN_PARENT, &parent, 8) || !parent || !join_read(parent + 8, &id, 8)) {
                parent = NULL;
                break;
            }
            uint32_t lo = 0, hi = n;
            int found = 0;
            while (lo < hi && !found) {
                uint32_t mid = (lo + hi) / 2;
                if (x[mid].runtime == id) {
                    found = 1;
                } else if (x[mid].runtime < id) {
                    lo = mid + 1;
                } else {
                    hi = mid;
                }
            }
            if (!found) {
                break;
            }
            p = parent;
            root = id;
        }
        x[i].root = root;
#ifdef JW_PLANT_CPROOT
        x[i].root ^= 1u;
#endif
        x[i].attach = parent;
    }
    {
        uintptr_t vt[12];
        uint32_t count[12], nvt = 0, other = 0;
        char row[400];
        int at;
        for (uint32_t i = 0; i < n; i++) {
            uint32_t k = 0;
            while (k < nvt && vt[k] != x[i].vtable) {
                ++k;
            }
            if (k == nvt) {
                if (nvt == 12) {
                    ++other;
                    continue;
                }
                vt[nvt] = x[i].vtable;
                count[nvt++] = 0;
            }
            ++count[k];
        }
        at = snprintf(row, sizeof(row), "created_classes n=%u", n);
        for (uint32_t k = 0; k < nvt && at > 0 && (size_t)at < sizeof(row); k++) {
            at += snprintf(row + at, sizeof(row) - (size_t)at, " %llx:%u",
                           (unsigned long long)(vt[k] >= (uintptr_t)image ? X4R(vt[k]) : vt[k]), count[k]);
        }
        if (other && at > 0 && (size_t)at < sizeof(row)) {
            snprintf(row + at, sizeof(row) - (size_t)at, " other:%u", other);
        }
        if (join_rx.nrows < JOIN_ROWS) {
            memcpy(join_rx.rows[join_rx.nrows], row, sizeof(row));
            ++join_rx.nrows;
        }
    }
    qsort(x, n, sizeof(*x), join_extra_root_cmp);
    join_extra_group *g = malloc(n * sizeof(*g));
    uint32_t ng = 0;
    if (!g) {
        return;
    }
    for (uint32_t i = 0; i < n; i++) {
        if (ng && g[ng - 1].root == x[i].root) {
            ++g[ng - 1].n;
            continue;
        }
        g[ng].root = x[i].root;
        g[ng].n = 1;
        g[ng].at = i;
        ++ng;
    }
    qsort(g, ng, sizeof(*g), join_extra_group_cmp);
    for (uint32_t k = 0; k < ng && k < 10u && join_rx.nrows < JOIN_ROWS; k++) {
        const join_extra_rec *r = &x[g[k].at];
        const join_extra_rec *top = r;
        for (uint32_t i = g[k].at; i < g[k].at + g[k].n; i++) {
            if (x[i].runtime == g[k].root) {
                top = &x[i];
            }
        }
        uintptr_t avt = 0;
        uint64_t aid = 0, akey = 0;
        unsigned klass = 0;
        char m1[JOIN_BULLET_MACRO], m2[JOIN_BULLET_MACRO];
        if (top->attach) {
            join_read(top->attach, &avt, 8);
            join_read(top->attach + 8, &aid, 8);
            akey = aid ? join_key(aid, &klass) : 0;
        }
        snprintf(
                join_rx.rows[join_rx.nrows++], sizeof(join_rx.rows[0]),
                "created_root runtime=%llx id=%016llx vtable=%llx macro=%s n=%u groups=%u attach=%016llx attach_runtime=%llx attach_vtable=%llx attach_macro=%s",
                (unsigned long long)g[k].root, (unsigned long long)top->portable,
                (unsigned long long)(top->vtable >= (uintptr_t)image ? X4R(top->vtable) : top->vtable),
                join_extra_macro(top->object, m1), g[k].n, ng, (unsigned long long)akey,
                (unsigned long long)aid, (unsigned long long)(avt >= (uintptr_t)image ? X4R(avt) : avt),
                join_extra_macro(top->attach, m2));
    }
    free(g);
}
/* The joiner's created identities the package does not name: counted, with sampled rows. */
static int join_admit_created(const join_tables *s, const join_tables *mine) {
    uint64_t *keys = NULL;
    uint32_t n = 0;
    unsigned rows = 0;
    join_extra_rec *extra = NULL;
    uint32_t nextra = 0, extra_cap = 0;
    int extra_ok = 1;
    for (uint32_t i = 0; i < s->nids; i++) {
        n += s->ids[i].klass == WORLD_KEY_CREATED;
    }
    if (n && !(keys = malloc(n * sizeof(*keys)))) {
        return join_fail_rx(JOIN_WHY_CAPTURE, "memory");
    }
    n = 0;
    for (uint32_t i = 0; i < s->nids; i++) {
        if (s->ids[i].klass == WORLD_KEY_CREATED) {
            keys[n++] = s->ids[i].portable;
        }
    }
    if (n) {
        qsort(keys, n, sizeof(*keys), join_u64_cmp);
    }
    for (uint32_t i = 0; i < mine->nids; i++) {
        const join_id_rec *m = &mine->ids[i];
        if (m->klass != WORLD_KEY_CREATED) {
            continue;
        }
        uint32_t lo = 0, hi = n;
        int found = 0;
        while (lo < hi && !found) {
            uint32_t mid = (lo + hi) / 2;
            if (keys[mid] == m->portable) {
                found = 1;
            } else if (keys[mid] < m->portable) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        if (found) {
            continue;
        }
        int loaded = join_unmapped_has(m->runtime);
        unsigned char *object = join_object(m->runtime);
        uintptr_t vtable = 0;
        if (object) {
            join_read(object, &vtable, 8);
        }
        ++join_rx.created_extra;
#ifdef JW_PLANT_CPEXTRA
        ++join_rx.created_extra;
#endif
        join_rx.created_extra_loaded += (uint64_t)loaded;
        /* for join_extra_rows; without memory only its rows are missing */
        if (extra_ok && nextra == extra_cap) {
            join_extra_rec *grown = realloc(extra, (extra_cap ? extra_cap * 2u : 256u) * sizeof(*extra));
            if (grown) {
                extra = grown;
                extra_cap = extra_cap ? extra_cap * 2u : 256u;
            } else {
                extra_ok = 0;
            }
        }
        if (extra_ok) {
            extra[nextra].runtime = m->runtime;
            extra[nextra].portable = m->portable;
            extra[nextra].root = 0;
            extra[nextra].object = object;
            extra[nextra].attach = NULL;
            extra[nextra].vtable = vtable;
            ++nextra;
        }
        if (rows < 3 && join_rx.nrows < JOIN_ROWS) {
            ++rows;
            snprintf(join_rx.rows[join_rx.nrows++], sizeof(join_rx.rows[0]),
                     "created side=joiner id=%016llx runtime=%llx vtable=%llx loaded=%d",
                     (unsigned long long)m->portable, (unsigned long long)m->runtime,
                     (unsigned long long)(vtable >= (uintptr_t)image ? X4R(vtable) : vtable), loaded);
        }
    }
    if (nextra && extra_ok) {
        qsort(extra, nextra, sizeof(*extra), join_u64_cmp);
        join_extra_rows(extra, nextra);
    }
    free(extra);
    free(keys);
    return 1;
}
#endif /* X4MP_RUST_JOIN_WORLD */
