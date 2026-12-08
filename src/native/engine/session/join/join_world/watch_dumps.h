/* Join world part: the OBJSAMPLE, NPCSLOT, LSTN, RSTORE, RGNOBJ and RECYF rows of the join watch
 * (diagnostic). Included by session/join/join_world.h only. */

/* ---- OBJSAMPLE (diagnostic) ---- */

/* JOIN_OBJSAMPLE (with the watch, after T+1): the first JOIN_SAMPLE_PER objects of each class below, in the
 * census's order, their first JOIN_SAMPLE_BYTES raw, by portable ID. The offsets where the joiner holds T or
 * -1 and the session another value name the times a load resets, per class. */
#define JOIN_SAMPLE_PER 12u
#define JOIN_SAMPLE_BYTES 0x1000u
static void join_objsample_dump(uint64_t tick) {
    /* ShipXS..XL, Station, NPC, Computer, DockingBay, BuildStorage, BuildProcessor, Weapon, Turret */
    static const uint32_t types[] = {0x2b7d738u, 0x2b7feb8u, 0x2b82440u, 0x2b9bff8u, 0x2b99a88u,
                                     0x2b764d8u, 0x2b38a48u, 0x2b462c8u, 0x2ad9ca0u, 0x2aaca18u,
                                     0x2aaa9d8u, 0x2b68278u, 0x2b6e910u};
    unsigned shown[sizeof(types) / sizeof(types[0])];
    memset(shown, 0, sizeof(shown));
    const size_t cap = 1u << 16;
    char *out = malloc(cap);
    size_t at = 0;
    if (!out) {
        return;
    }
    const unsigned total = world_hash_count + world_hash_created_count;
    static unsigned char raw[JOIN_SAMPLE_BYTES];
    for (unsigned i = 0; i < total; i++) {
        const world_hash_item *item = world_hash_item_at(i);
        unsigned char *o = item->runtime ? join_object(item->runtime) : NULL;
        uintptr_t vt = 0;
        if (!o || !join_read(o, &vt, 8) || vt < (uintptr_t)image) {
            continue;
        }
        unsigned k = 0;
        for (; k < sizeof(types) / sizeof(types[0]); k++) {
            if (X4R(vt) == types[k]) {
                break;
            }
        }
        if (k >= sizeof(types) / sizeof(types[0]) || shown[k] >= JOIN_SAMPLE_PER) {
            continue;
        }
        if (!join_read(o, raw, JOIN_SAMPLE_BYTES)) {
            continue;
        }
        ++shown[k];
        if (at + 2u * JOIN_SAMPLE_BYTES + 160u >= cap) {
            crash_note_write(out, (int)at);
            at = 0;
        }
        at += (size_t)snprintf(out + at, cap - at,
                               "[X4LAN] NATIVE_GATE JOIN_OBJSAMPLE tick=%llu id=%llx type=%x raw=",
                               (unsigned long long)tick, (unsigned long long)item->saved, types[k]);
        static const char digits[] = "0123456789abcdef";
        for (unsigned b = 0; b < JOIN_SAMPLE_BYTES && at + 3u < cap; b++) {
            out[at++] = digits[raw[b] >> 4];
            out[at++] = digits[raw[b] & 15u];
        }
        at += (size_t)snprintf(out + at, cap - at, "\r\n");
    }
    if (at) {
        crash_note_write(out, (int)at);
    }
    free(out);
}

/* ---- NPCSLOT (diagnostic) ---- */

/* JOIN_NPCSLOT (with the watch, after T+1): every NPC's +0x5a0, which NPC Move needs set to run its behaviour
 * block. Rows id:set:vt:[+0x1f0] (vt the pointee's vtable RVA, 0 outside the image), 48 per line. */
static void join_jobdump(char side, uint64_t tick); /* session/join/join.h: JOIN_JOBDUMP */
static void join_jobq_dump(char side, uint64_t tick); /* session/join/join.h: JOIN_JOBQ */
static void join_jobcnt_dump(uint64_t tick); /* session/join/join.h: JOIN_JOBCNT */
static void join_codew_step(uint64_t completed); /* session/join/join.h: JOIN_CODEW */
#define JOIN_NPC_VT 0x2b38a48u
#define JOIN_NPC_SLOT 0x5a0u
static void join_npcslot_dump(char side, uint64_t tick) {
    const size_t cap = 1u << 16;
    char *out = malloc(cap);
    size_t at = 0;
    unsigned n = 0, set = 0, line = 0, nraw = 0;
    unsigned char *raw_npc[16];
    uint64_t raw_id[16];
    if (!out) {
        return;
    }
    const unsigned total = world_hash_count + world_hash_created_count;
    for (unsigned i = 0; i < total; i++) {
        const world_hash_item *item = world_hash_item_at(i);
        unsigned char *o = item->runtime ? join_object(item->runtime) : NULL;
        uintptr_t vt = 0;
        if (!o || !join_read(o, &vt, 8) || vt != (uintptr_t)X4P(JOIN_NPC_VT)) {
            continue;
        }
        unsigned char *p = NULL;
        uintptr_t pvt = 0;
        uint64_t index = 0;
        (void)join_read(o + JOIN_NPC_SLOT, &p, 8);
        if (p) {
            (void)join_read(p, &pvt, 8);
            (void)join_read(p + 0x1f0, &index, 8);
            ++set;
            if (nraw < 16u) {
                raw_npc[nraw] = o;
                raw_id[nraw++] = item->saved;
            }
        }
        ++n;
        const uint32_t rva =
                pvt >= (uintptr_t)image && X4R(pvt) < JOIN_FLIGHT_IMAGE ? (uint32_t)(X4R(pvt)) : 0u;
        if (!line) {
            at += (size_t)snprintf(out + at, cap - at,
                                   "[X4LAN] NATIVE_GATE JOIN_NPCSLOT side=%c tick=%llu rows=", side,
                                   (unsigned long long)tick);
        }
        at += (size_t)snprintf(out + at, cap - at, "%s%llx:%d:%x:%llx", line ? ";" : "",
                               (unsigned long long)item->saved, p ? 1 : 0, rva, (unsigned long long)index);
        if (++line >= 48u) {
            at += (size_t)snprintf(out + at, cap - at, "\r\n");
            line = 0;
        }
        if (at + 512u >= cap) {
            crash_note_write(out, (int)at);
            at = 0;
        }
    }
    if (line) {
        at += (size_t)snprintf(out + at, cap - at, "\r\n");
    }
    at += (size_t)snprintf(out + at, cap - at,
                           "[X4LAN] NATIVE_GATE JOIN_NPCSLOT_SUM side=%c tick=%llu npcs=%u set=%u\r\n", side,
                           (unsigned long long)tick, n, set);
    /* JOIN_NPCANIM: the NPC's +0x4e0 .. +0x5e0 and its animation state's first 0x240 bytes */
    for (unsigned k = 0; k < nraw; k++) {
        static const char digits[] = "0123456789abcdef";
        unsigned char npc[0x100], anim[0x240];
        unsigned char *p = NULL;
        if (at + 2u * (sizeof(npc) + sizeof(anim)) + 200u >= cap) {
            crash_note_write(out, (int)at);
            at = 0;
        }
        memset(npc, 0, sizeof(npc));
        memset(anim, 0, sizeof(anim));
        (void)join_read(raw_npc[k] + 0x4e0, npc, sizeof(npc));
        (void)join_read(raw_npc[k] + JOIN_NPC_SLOT, &p, 8);
        if (p) {
            (void)join_read(p, anim, sizeof(anim));
        }
        at += (size_t)snprintf(out + at, cap - at,
                               "[X4LAN] NATIVE_GATE JOIN_NPCANIM side=%c tick=%llu id=%llx npc4e0=", side,
                               (unsigned long long)tick, (unsigned long long)raw_id[k]);
        for (unsigned b = 0; b < sizeof(npc); b++) {
            out[at++] = digits[npc[b] >> 4];
            out[at++] = digits[npc[b] & 15u];
        }
        at += (size_t)snprintf(out + at, cap - at, " anim=");
        for (unsigned b = 0; b < sizeof(anim); b++) {
            out[at++] = digits[anim[b] >> 4];
            out[at++] = digits[anim[b] & 15u];
        }
        at += (size_t)snprintf(out + at, cap - at, "\r\n");
    }
    crash_note_write(out, (int)at);
    free(out);
}

/* ---- LSTN (diagnostic) ---- */

/* JOIN_LSTN (with JOIN_WATCH): an event source's listeners in delivery order. A source keeps a vector of
 * {type, vector of listeners} entries sorted by type, which DeliverEvent walks in order, and a script source
 * also a tree of (type, listener) and its sources. Per watched object: both, the listeners as
 * kind.owner.script (1 AIScriptContext, 2 AICallStackContext, 3 a component, 0 vtable RVA). */
#define JOIN_LSTN_AI_VT 0x2c6a270u /* AI::AIScriptContext */
#define JOIN_LSTN_STACK_VT 0x2c690b8u /* AI::AICallStackContext */
static join_engine join_lstn_engine(void); /* session/join/join.h: join_engine_get */
static unsigned join_lstn_key(const join_engine *e, unsigned char *l, uint64_t *owner, uint64_t *script) {
    uintptr_t vt = 0;
    uint64_t runtime = 0;
    *owner = *script = 0;
    if (!l || !join_read(l, &vt, 8)) {
        return 0;
    }
    unsigned char *ctx = NULL;
    unsigned kind = 0;
    if (vt == (uintptr_t)X4P(JOIN_LSTN_AI_VT)) {
        ctx = l;
        kind = 1;
    } else if (vt == (uintptr_t)X4P(JOIN_LSTN_STACK_VT)) {
        if (!join_read(l + 0xc8, &ctx, 8)) {
            ctx = NULL;
        }
        kind = 2;
    }
    if (kind) {
        join_ctx_rec k;
        unsigned f = 0;
        if (ctx && join_ctx_key(e, (uintptr_t)ctx, &k, &f)) {
            *owner = k.owner;
            *script = k.script;
        }
        return kind;
    }
    if (join_read(l + 8, &runtime, 8) && runtime && join_object(runtime) == l) {
        unsigned klass;
        *owner = join_key(runtime, &klass);
        return 3;
    }
    *owner = vt >= (uintptr_t)image && X4R(vt) < JOIN_FLIGHT_IMAGE ? (uint64_t)(X4R(vt)) : 0u;
    return 0;
}
static size_t join_lstn_dump(char *out, size_t cap, char side, uint64_t tick, uint64_t portable,
                             unsigned char *o) {
    const join_engine e = join_lstn_engine();
    size_t at = 0;
    uintptr_t table = 0, v[2] = {0, 0};
    at += (size_t)snprintf(out + at, cap - at,
                           "[X4LAN] NATIVE_GATE JOIN_LSTN side=%c tick=%llu id=%llx t28=", side,
                           (unsigned long long)tick, (unsigned long long)portable);
    if (join_read(o + 0x28, &table, 8) && table && join_read((void *)table, v, 16) && v[1] >= v[0] &&
        (v[1] - v[0]) % 0x28u == 0 && (v[1] - v[0]) / 0x28u <= 512u) {
        for (uintptr_t p = v[0]; p < v[1] && at + 4096 < cap; p += 0x28u) {
            int32_t type = 0;
            uintptr_t lv[2] = {0, 0};
            if (!join_read((void *)p, &type, 4) || !join_read((void *)(p + 8), lv, 16) || lv[1] < lv[0] ||
                (lv[1] - lv[0]) & 7u) {
                continue;
            }
            const uint64_t n = (lv[1] - lv[0]) / 8u;
            at += (size_t)snprintf(out + at, cap - at, "%d/%llu:", type, (unsigned long long)n);
            for (uint64_t k = 0; k < n && k < 24u && at + 128 < cap; k++) {
                unsigned char *l = NULL;
                uint64_t ow = 0, sc = 0;
                if (!join_read((void *)(lv[0] + 8u * k), &l, 8)) {
                    continue;
                }
                const unsigned kind = join_lstn_key(&e, l, &ow, &sc);
                at += (size_t)snprintf(out + at, cap - at, "%u.%llx.%08x", kind, (unsigned long long)ow,
                                       (uint32_t)sc);
                /* the listener's own sources as keys, '!' when this source is not among them (a
                 * registration its context does not know) */
                uintptr_t s[2] = {0, 0};
                if (kind && kind < 3u && join_read(l + 0x38, s, 16) && s[1] >= s[0] &&
                    !((s[1] - s[0]) & 7u) && (s[1] - s[0]) / 8u <= 64u) {
                    int has = 0;
                    at += (size_t)snprintf(out + at, cap - at, "{");
                    for (uintptr_t q = s[0]; q < s[1] && at + 64 < cap; q += 8u) {
                        unsigned char *x = NULL;
                        uint64_t rt = 0;
                        unsigned klass;
                        if (!join_read((void *)q, &x, 8) || !x) {
                            continue;
                        }
                        if (x == o) {
                            has = 1;
                        }
                        if (q < s[0] + 64u && join_read(x + 8, &rt, 8)) {
                            at += (size_t)snprintf(out + at, cap - at, "%llx,",
                                                   (unsigned long long)(rt ? join_key(rt, &klass) : 0));
                        }
                    }
                    at += (size_t)snprintf(out + at, cap - at, "}%s", has ? "" : "!");
                }
                at += (size_t)snprintf(out + at, cap - at, ";");
            }
            at += (size_t)snprintf(out + at, cap - at, "|");
        }
    } else {
        at += (size_t)snprintf(out + at, cap - at, "-");
    }
    {
        uintptr_t s[2] = {0, 0};
        if (join_read(o + 0x38, s, 16) && s[1] >= s[0] && !((s[1] - s[0]) & 7u)) {
            at += (size_t)snprintf(out + at, cap - at,
                                   " v38=%llu:", (unsigned long long)((s[1] - s[0]) / 8u));
            for (uintptr_t p = s[0]; p < s[1] && p < s[0] + 64u && at + 64 < cap; p += 8u) {
                unsigned char *x = NULL;
                uint64_t rt = 0;
                unsigned klass;
                if (join_read((void *)p, &x, 8) && x && join_read(x + 8, &rt, 8)) {
                    at += (size_t)snprintf(out + at, cap - at, "%llx%s;",
                                           (unsigned long long)(rt ? join_key(rt, &klass) : 0),
                                           x == o ? "=self" : "");
                }
            }
        }
    }
    {
        unsigned char *hdr = o + 0x50, *node = NULL;
        uint64_t size = 0;
        (void)join_read(hdr + 0x28, &size, 8);
        at += (size_t)snprintf(out + at, cap - at, " m50=%llu:", (unsigned long long)size);
        if (join_read(hdr + 8, &node, 8) && node && node != hdr) {
            unsigned char *l = NULL;
            for (unsigned g = 0; g < 64 && join_read(node + 8, &l, 8) && l; g++) {
                node = l; /* leftmost */
            }
            for (unsigned k = 0; k < 128 && node && node != hdr && at + 128 < cap;
                 k++, node = join_evq_next(node)) {
                int32_t type = 0;
                unsigned char *li = NULL;
                uint64_t ow = 0, sc = 0;
                if (!join_read(node + 0x20, &type, 4) || !join_read(node + 0x28, &li, 8)) {
                    break;
                }
                const unsigned kind = join_lstn_key(&e, li, &ow, &sc);
                at += (size_t)snprintf(out + at, cap - at, "%d/%u.%llx.%08x;", type, kind,
                                       (unsigned long long)ow, (uint32_t)sc);
            }
        }
    }
    at += (size_t)snprintf(out + at, cap - at, "\r\n");
    return at < cap ? at : cap;
}

/* ---- RSTORE, RGNOBJ, RECYF: the salvage search (diagnostic) ---- */

/* JOIN_RSTORE (with JOIN_WATCH): the region manager's store that the salvage search walks before it spawns a
 * recyclable (determinism/attention/region_camera.h field_fill): per entry the cell's key, its fields, their
 * records and the consumed ones. */
static size_t join_rstore_dump(char *out, size_t cap, char side, uint64_t tick) {
    unsigned char *manager = NULL, **v[2] = {NULL, NULL};
    size_t at = 0;
    uint64_t total = 0, consumed = 0;
    if (!join_read(X4P(0x6cf21e0u), &manager, 8) || !manager || !join_read(manager + 0x60 + 0x40, v, 16) ||
        v[1] < v[0]) {
        return 0;
    }
    const size_t n = (size_t)(v[1] - v[0]);
    at += (size_t)snprintf(out + at, cap - at,
                           "[X4LAN] NATIVE_GATE JOIN_RSTORE side=%c tick=%llu entries=%llu\r\n", side,
                           (unsigned long long)tick, (unsigned long long)n);
    for (size_t i = 0; i < n && i < 4096u && at + 512 < cap; i++) {
        unsigned char *entry = NULL, *cell = NULL, *walk = NULL;
        uint64_t runtime = 0, key = 0;
        unsigned klass;
        uint32_t fields = 0;
        uint64_t recs = 0, cons = 0;
        if (!join_read(v[0] + i, &entry, 8) || !entry) {
            continue;
        }
        if (join_read(entry + 0x8e0, &cell, 8) && cell && join_read(cell + 8, &runtime, 8) && runtime) {
            key = join_key(runtime, &klass);
        }
        unsigned char *const header = entry + 0x10;
        (void)join_read(entry + 0x30, &walk, 8);
        for (unsigned g = 0; walk && walk != header && g < 256u; g++) {
            unsigned char *list = NULL, *node = NULL;
            ++fields;
            if (join_read(walk + 0x28, &list, 8) && list && join_read(list, &node, 8)) {
                for (unsigned k = 0; node && node != list && k < 4096u; k++) {
                    unsigned char c = 0;
                    (void)join_read(node + 0x90, &c, 1);
                    ++recs;
                    cons += c != 0;
                    if (!join_read(node, &node, 8)) {
                        break;
                    }
                }
            }
            unsigned char *right = NULL;
            if (join_read(walk + 0x10, &right, 8) && right) {
                unsigned char *l = NULL;
                while (join_read(right + 8, &l, 8) && l) {
                    right = l;
                }
                walk = right;
                continue;
            }
            unsigned char *parent = NULL;
            for (unsigned up = 0; up < 64u; up++) {
                unsigned char *pl = NULL;
                if (!join_read(walk, &parent, 8) || !parent || !join_read(parent + 8, &pl, 8)) {
                    parent = NULL;
                    break;
                }
                if (pl == walk) {
                    break;
                }
                walk = parent;
            }
            walk = parent;
        }
        total += recs;
        consumed += cons;
        at += (size_t)snprintf(
                out + at, cap - at,
                "[X4LAN] NATIVE_GATE JOIN_RSTORE side=%c tick=%llu i=%llu cell=%llx fields=%u records=%llu consumed=%llu\r\n",
                side, (unsigned long long)tick, (unsigned long long)i, (unsigned long long)key, fields,
                (unsigned long long)recs, (unsigned long long)cons);
    }
    at += (size_t)snprintf(
            out + at, cap - at,
            "[X4LAN] NATIVE_GATE JOIN_RSTORE side=%c tick=%llu total records=%llu consumed=%llu\r\n", side,
            (unsigned long long)tick, (unsigned long long)total, (unsigned long long)consumed);
    return at < cap ? at : cap;
}
/* JOIN_RGNOBJ (with JOIN_WATCH on a region): the salvage search walks a region's own object list before its
 * fields. Per watched U::Region: the list in order as portable keys, and its fields' count. */
#define JOIN_RGN_VTABLE 0x2b2ad60u
/* The joiner's runtime ID of a watched portable: its own table's, else (an object its identity table leaves
 * out, a region) the session's runtime ID when that object exists here, since the load keeps saved IDs. */
static uint64_t join_watch_runtime(const join_tables *s, const join_tables *mine, uint64_t portable) {
    uint64_t r = join_runtime_of(mine, portable);
    if (r) {
        return r;
    }
    for (uint32_t k = 0; k < s->nids; k++) {
        if (s->ids[k].portable == portable) {
            return join_object(s->ids[k].runtime) ? s->ids[k].runtime : 0;
        }
    }
    return 0;
}
static size_t join_rgnobj_dump(char *out, size_t cap, char side, uint64_t tick, uint64_t portable,
                               unsigned char *o) {
    uintptr_t vt = 0, v[2] = {0, 0}, f[2] = {0, 0};
    size_t at = 0;
    if (!join_read(o, &vt, 8) || vt != (uintptr_t)X4P(JOIN_RGN_VTABLE) || !join_read(o + 0x2a0, v, 16) ||
        v[1] < v[0] || (v[1] - v[0]) & 7u) {
        return 0;
    }
    (void)join_read(o + 0x288, f, 16);
    at += (size_t)snprintf(
            out + at, cap - at,
            "[X4LAN] NATIVE_GATE JOIN_RGNOBJ side=%c tick=%llu id=%llx fields=%llu objects=%llu:", side,
            (unsigned long long)tick, (unsigned long long)portable,
            (unsigned long long)(f[1] >= f[0] ? (f[1] - f[0]) / 8u : 0),
            (unsigned long long)((v[1] - v[0]) / 8u));
    for (uintptr_t p = v[0]; p < v[1] && p < v[0] + 8u * 512u && at + 40 < cap; p += 8u) {
        uint64_t runtime = 0;
        unsigned klass;
        if (join_read((void *)p, &runtime, 8)) {
            at += (size_t)snprintf(out + at, cap - at, "%s%llx", p == v[0] ? "" : ",",
                                   (unsigned long long)(runtime ? join_key(runtime, &klass) : 0));
        }
    }
    /* every field with objects in its spawned list (+0x90): index:length, the first six as portable keys */
    for (uintptr_t q = f[0]; f[1] > f[0] && q < f[1] && q < f[0] + 8u * 512u && at + 256 < cap; q += 8) {
        unsigned char *field = NULL, *sent = NULL, *node = NULL;
        unsigned n = 0;
        uint64_t keys[6];
        if (!join_read((void *)q, &field, 8) || !field || !join_read(field + 0x90, &sent, 8) || !sent ||
            !join_read(sent, &node, 8)) {
            continue;
        }
        for (unsigned g = 0; node && node != sent && g < 100000u; g++) {
            unsigned char *obj = NULL;
            uint64_t rt = 0;
            unsigned klass;
            if (n < 6u) {
                keys[n] = 0;
                if (join_read(node + 0x10, &obj, 8) && obj && join_read(obj + 8, &rt, 8) && rt) {
                    keys[n] = join_key(rt, &klass);
                }
                if (!keys[n]) {
                    keys[n] = rt | (1ull << 62);
                }
            }
            ++n;
            if (!join_read(node, &node, 8)) {
                break;
            }
        }
        if (!n) {
            continue;
        }
        at += (size_t)snprintf(out + at, cap - at, " f%u:%u[", (unsigned)((q - f[0]) / 8u), n);
        for (unsigned k = 0; k < n && k < 6u; k++) {
            at += (size_t)snprintf(out + at, cap - at, "%s%llx", k ? "," : "", (unsigned long long)keys[k]);
        }
        at += (size_t)snprintf(out + at, cap - at, "]");
    }
    at += (size_t)snprintf(out + at, cap - at, "\r\n");
    return at < cap ? at : cap;
}
/* JOIN_RECYF (with JOIN_WATCH on a U::Recyclable): the salvage search's field pass walks each of a region's
 * fields and its spawned-object list. Per watched recyclable: every offset of its first 0x1000 bytes holding
 * a U::Region pointer, and for that region the fields whose list holds the recyclable (index:list length), or
 * none. */
#define JOIN_RECY_VTABLE 0x2acca90u
static size_t join_recyf_dump(char *out, size_t cap, char side, uint64_t tick, uint64_t portable,
                              unsigned char *o) {
    uintptr_t vt = 0;
    size_t at = 0;
    if (!join_read(o, &vt, 8) || vt != (uintptr_t)X4P(JOIN_RECY_VTABLE)) {
        return 0;
    }
    at += (size_t)snprintf(out + at, cap - at, "[X4LAN] NATIVE_GATE JOIN_RECYF side=%c tick=%llu id=%llx",
                           side, (unsigned long long)tick, (unsigned long long)portable);
    unsigned found = 0;
    for (unsigned off = 8; off < 0x1000u && at + 512 < cap; off += 8) {
        unsigned char *p = NULL;
        uintptr_t pvt = 0;
        if (!join_read(o + off, &p, 8) || !p || !join_read(p, &pvt, 8) ||
            pvt != (uintptr_t)X4P(JOIN_RGN_VTABLE)) {
            continue;
        }
        ++found;
        uintptr_t f[2] = {0, 0};
        uint64_t rt = 0;
        unsigned klass;
        (void)join_read(p + 8, &rt, 8);
        at += (size_t)snprintf(out + at, cap - at, " region@%x=%llx", off,
                               (unsigned long long)(rt ? join_key(rt, &klass) : 0));
        if (!join_read(p + 0x288, f, 16) || f[1] < f[0] || (f[1] - f[0]) / 8u > 4096u) {
            continue;
        }
        int any = 0;
        for (uintptr_t q = f[0]; q < f[1] && at + 64 < cap; q += 8) {
            unsigned char *field = NULL, *sent = NULL, *node = NULL;
            unsigned n = 0;
            int in = 0;
            if (!join_read((void *)q, &field, 8) || !field || !join_read(field + 0x90, &sent, 8) || !sent ||
                !join_read(sent, &node, 8)) {
                continue;
            }
            for (unsigned g = 0; node && node != sent && g < 100000u; g++) {
                unsigned char *obj = NULL;
                (void)join_read(node + 0x10, &obj, 8);
                if (obj == o) {
                    in = 1;
                }
                ++n;
                if (!join_read(node, &node, 8)) {
                    break;
                }
            }
            if (in) {
                at += (size_t)snprintf(out + at, cap - at, " in=%u:%u", (unsigned)((q - f[0]) / 8u), n);
                any = 1;
            }
        }
        if (!any) {
            at += (size_t)snprintf(out + at, cap - at, " in=none");
        }
    }
    if (!found) {
        at += (size_t)snprintf(out + at, cap - at, " region=none");
    }
    at += (size_t)snprintf(out + at, cap - at, "\r\n");
    return at < cap ? at : cap;
}
