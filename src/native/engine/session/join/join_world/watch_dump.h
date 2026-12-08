/* Join world part: the join watch's rows of each watched object (diagnostic). Included by
 * session/join/join_world.h only. */

/* ---- The watch dump (diagnostic) ---- */

static int join_anis_read(unsigned char *seq, join_anis_rec *r); /* ANIS, in the second half */
/* Every row of the join watch for one side and tick: the watched objects level by level, then the hooks'
 * rows since the last dump. */
static void join_watch_dump(char side, uint64_t tick) {
    if (!join_watch.n) {
        return;
    }
    {
        size_t cap = 1u << 20;
        char *o = malloc(cap);
        if (o) {
            const size_t at = join_rstore_dump(o, cap, side, tick);
            if (at) {
                crash_note_write(o, (int)at);
            }
            free(o);
        }
    }
    if (side == 't' || side == 'k' || side == 's') {
        join_npcslot_dump(side, tick);
    }
    if (side == 't' || side == 'k' || side == 's') {
        join_jobdump(side, tick);
        join_jobq_dump(side, tick);
    }
    if (side == 't') {
        join_objsample_dump(tick);
    }
    if (side == 't') {
        join_refcounts_dump(tick);
    }
    /* JOIN_WATCHPCF's call sites, once; the thunk page exists from the gate's start */
    {
        static int tried;
        if (!tried && thunk) {
            tried = 1;
            (void)join_pcf_install();
        }
    }
    join_rprt_install();
    const uint32_t cur = join_view_index();
    size_t cap = 1u << 18, at = 0;
    char *out = malloc(cap);
    if (!out) {
        return;
    }
    for (unsigned i = 0; i < join_watch.n; i++) {
        unsigned char *level = join_watch.runtime[i] ? join_object(join_watch.runtime[i]) : NULL,
                      *below = NULL;
        join_watch.object[i] = level;
        if (!level) {
            at += (size_t)snprintf(out + at, cap - at,
                                   "[X4LAN] NATIVE_GATE JOIN_WATCH side=%c tick=%llu id=%llx missing\r\n",
                                   side, (unsigned long long)tick,
                                   (unsigned long long)join_watch.portable[i]);
            continue;
        }
        /* JOIN_WATCHREFS after T+1, T+50 and T+57 */
        {
            const uint64_t rel = tick - join_watch.tick;
            if ((rel == 1u || rel == 50u || rel == 57u) && at + 65536u < cap) {
                at += join_watch_refs(out + at, cap - at, side, tick, join_watch.portable[i], level);
            }
        }
        if (at + 65536u < cap) {
            /* JOIN_LSTN: its listeners in order */
            at += join_lstn_dump(out + at, cap - at, side, tick, join_watch.portable[i], level);
        }
        if (at + 65536u < cap) {
            /* JOIN_RGNOBJ: a region's objects */
            at += join_rgnobj_dump(out + at, cap - at, side, tick, join_watch.portable[i], level);
        }
        if (at + 65536u < cap) {
            /* JOIN_RECYF: a recyclable's field lists */
            at += join_recyf_dump(out + at, cap - at, side, tick, join_watch.portable[i], level);
        }
        for (unsigned lvl = 0; lvl < JOIN_WATCH_LEVELS && level && at + 2600 < cap; lvl++) {
            uintptr_t vt = 0;
            unsigned char *parent = NULL;
            uint32_t flags = 0;
            (void)join_read(level, &vt, 8);
            (void)join_read(level + JOIN_WATCH_PARENT, &parent, 8);
            (void)join_read(level + JOIN_WATCH_FLAGS, &flags, 4);
            const uint32_t rva =
                    vt >= (uintptr_t)image && X4R(vt) < JOIN_FLIGHT_IMAGE ? (uint32_t)(X4R(vt)) : 0u;
            at += (size_t)snprintf(
                    out + at, cap - at,
                    "[X4LAN] NATIVE_GATE JOIN_WATCH side=%c tick=%llu id=%llx lvl=%u key=%llx vt=%x par=%llx f=%08x cco=%d",
                    side, (unsigned long long)tick, (unsigned long long)join_watch.portable[i], lvl,
                    (unsigned long long)join_watch_key(level), rva,
                    (unsigned long long)join_watch_key(parent), flags, join_watch_call(level, 0x1340u, 0, 0));
            for (uint32_t rel = 0; rel < 2u; rel++) {
                const unsigned char *view = level + JOIN_VIEW_SLOTS + (size_t)(cur ^ rel) * 0x80u;
                unsigned char *vp = NULL;
                uintptr_t ch[2] = {0, 0};
                uint32_t vf = 0;
                uint64_t nch = 0;
                int has = -1;
                (void)join_read(view, &vp, 8);
                (void)join_read(view + 0x3c, &vf, 4);
                if (join_read(view + 0x10, ch, 16) && ch[1] >= ch[0] && !((ch[1] - ch[0]) & 7u) &&
                    (ch[1] - ch[0]) / 8u <= 65536u) {
                    nch = (ch[1] - ch[0]) / 8u;
                    if (below) {
                        has = 0;
                        for (uint64_t k = 0; k < nch; k++) {
                            uintptr_t c = 0;
                            if (join_read((void *)(ch[0] + k * 8u), &c, 8) && c == (uintptr_t)below) {
                                has = 1;
                                break;
                            }
                        }
                    }
                }
                at += (size_t)snprintf(out + at, cap - at, " v%u=%llx:%llu:%d:%08x", rel,
                                       (unsigned long long)join_watch_key(vp), (unsigned long long)nch, has,
                                       vf);
                if (!lvl) {
                    /* the published pose's position ('-' none: the radar takes the live transform) */
                    unsigned char *pose = NULL;
                    float pos[3];
                    if (join_read(view + JOIN_VIEW_POSE, &pose, 8) && pose && join_read(pose, pos, 12)) {
                        at += (size_t)snprintf(out + at, cap - at, ":p=%08x,%08x,%08x", *(uint32_t *)&pos[0],
                                               *(uint32_t *)&pos[1], *(uint32_t *)&pos[2]);
                    } else {
                        at += (size_t)snprintf(out + at, cap - at, ":p=-");
                    }
                }
                if (!lvl) {
                    /* docked internally in this view, as the ship's own test asks it */
                    unsigned char *live = join_watch_live(vp);
                    int dock = -1;
                    if (live) {
                        int isa = join_watch_call(live, 0x11e8u, 0x28, 1);
                        dock = isa <= 0 ? isa : join_watch_call(live, 0x13a0u, 0, 0);
                    }
                    at += (size_t)snprintf(out + at, cap - at, ":%d", dock);
                }
            }
            if (!lvl) {
                unsigned char *w = join_grav_worker(), *unit = NULL;
                uintptr_t uvt = 0;
                uint64_t runtime = join_watch.runtime[i];
                at += (size_t)snprintf(out + at, cap - at, " isa49=%d",
                                       join_watch_call(level, 0x11e8u, 0x49, 1));
                {
                    uint32_t attention = 0;
                    (void)join_read(level + 0x1ec, &attention, 4);
                    at += (size_t)snprintf(out + at, cap - at, " att=%u", attention);
                }
                /* ctl=: what the control link writes on the entity: the post's word, whether the post is set,
                 * the flags and the controlled object as a portable key */
                {
                    uint64_t c0 = 0, c8 = 0, cid = 0;
                    uint32_t d0 = 0;
                    unsigned kl = 0;
                    (void)join_read(level + 0x3c0, &c0, 8);
                    (void)join_read(level + 0x3c8, &c8, 8);
                    (void)join_read(level + 0x3d0, &d0, 4);
                    (void)join_read(level + 0x6a30, &cid, 8);
                    uint64_t ckey = cid ? join_key(cid, &kl) : 0;
                    const uintptr_t c8i =
                            (uintptr_t)c8 >= (uintptr_t)image && X4R((uintptr_t)c8) < JOIN_FLIGHT_IMAGE
                                    ? X4R((uintptr_t)c8)
                                    : 0;
                    at += (size_t)snprintf(out + at, cap - at, " ctl=%llx:%d:%llx:%08x:%llx",
                                           (unsigned long long)c0, c8 != 0, (unsigned long long)c8i, d0,
                                           (unsigned long long)(ckey  ? ckey
                                                                : cid ? (cid | (1ull << 62))
                                                                      : 0));
                    /* a U::NPC only: its first reference slot holding a controllable, as a portable key, and
                     * the test behind 'controlled' (vtable slot 0x1c50) */
                    uintptr_t evt = 0;
                    if (join_read(level, &evt, 8) && evt == (uintptr_t)X4P(0x2b38a48u)) {
                        unsigned char *sb = NULL, *se = NULL, *slot = NULL;
                        uint64_t skey = 0;
                        if (join_read(level + 0x308, &sb, 8) && join_read(level + 0x310, &se, 8) && sb &&
                            se >= sb && (size_t)(se - sb) <= 0x400u) {
                            for (unsigned char *q = sb; q < se; q += 8) {
                                if (join_read(q, &slot, 8) && slot &&
                                    join_watch_call(slot, 0x11e8u, 0x70, 1) == 1) {
                                    skey = join_watch_key(slot);
                                    break;
                                }
                            }
                        }
                        at += (size_t)snprintf(out + at, cap - at, ":%llx:%d", (unsigned long long)skey,
                                               join_watch_call(level, 0x1c50u, 1, 1));
                        /* links=: the list size of each connection link kind 1 .. 4, then kind 2's first
                         * link: its target component as a portable key and whether it is set. The
                         * 'controlled' test wants kind 2's target to be the post's control position. */
                        unsigned char *lc = NULL, *lb = NULL, *le = NULL;
                        uint32_t lcount = 0;
                        at += (size_t)snprintf(out + at, cap - at, " links=");
                        if (join_read(level + 0xc0, &lc, 8) && lc && join_read(lc, &lb, 8) &&
                            join_read(lc + 8, &le, 8) && join_read(lc + 0x18, &lcount, 4) && lb && le >= lb &&
                            (size_t)(le - lb) <= 0x18u * 16u) {
                            const unsigned nb = (unsigned)((size_t)(le - lb) / 0x18u);
                            at += (size_t)snprintf(out + at, cap - at, "%u/%u", lcount, nb);
                            for (unsigned k = 0; k < 4u && k < nb; k++) {
                                uint64_t lsize = 0;
                                (void)join_read(lb + k * 0x18u + 8u, &lsize, 8);
                                at += (size_t)snprintf(out + at, cap - at, ":%llu",
                                                       (unsigned long long)lsize);
                            }
                            unsigned char *head = NULL, *node = NULL, *link = NULL, *tgt = NULL,
                                          *tslot = NULL;
                            uint64_t lsize = 0;
                            if (nb >= 2u && join_read(lb + 0x18u + 8u, &lsize, 8) && lsize &&
                                join_read(lb + 0x18u, &head, 8) && head && join_read(head, &node, 8) &&
                                node && node != head && join_read(node + 0x20, &link, 8) && link) {
                                (void)join_read(link + 0x18, &tgt, 8);
                                (void)join_read(link + 0x20, &tslot, 8);
                                at += (size_t)snprintf(out + at, cap - at, ":k2=%llx/%d",
                                                       (unsigned long long)join_watch_key(tgt),
                                                       tslot != NULL);
                            }
                            /* a kind-2 entry without a link: the bucket, its first node, the link's and the
                             * slot's vtable RVA and first 0x40 bytes, pointers raw */
                            if (nb >= 2u) {
                                at += (size_t)snprintf(out + at, cap - at, " k2b=");
                                at += join_watch_hex(out + at, cap - at, lb + 0x18u, 0x18);
                                if (head && node && node != head) {
                                    at += (size_t)snprintf(out + at, cap - at, " k2n=");
                                    at += join_watch_hex(out + at, cap - at, node, 0x40);
                                }
                                uintptr_t lvt = 0, svt = 0;
                                if (link && join_read(link, &lvt, 8)) {
                                    at += (size_t)snprintf(out + at, cap - at, " k2l=%x:",
                                                           lvt >= (uintptr_t)image &&
                                                                           X4R(lvt) < JOIN_FLIGHT_IMAGE
                                                                   ? (uint32_t)(X4R(lvt))
                                                                   : 0u);
                                    at += join_watch_hex(out + at, cap - at, link, 0x40);
                                }
                                if (tslot && join_read(tslot, &svt, 8)) {
                                    at += (size_t)snprintf(out + at, cap - at, " k2s=%x:",
                                                           svt >= (uintptr_t)image &&
                                                                           X4R(svt) < JOIN_FLIGHT_IMAGE
                                                                   ? (uint32_t)(X4R(svt))
                                                                   : 0u);
                                    at += join_watch_hex(out + at, cap - at, tslot, 0x40);
                                }
                            }
                        } else {
                            at += (size_t)snprintf(out + at, cap - at, "-");
                        }
                    }
                }
                for (uint32_t rel = 0; rel < 2u; rel++) { /* both view blocks whole (pointers raw) */
                    at += (size_t)snprintf(out + at, cap - at, " vb%u=", rel);
                    at += join_watch_hex(out + at, cap - at,
                                         level + JOIN_VIEW_SLOTS + (size_t)(cur ^ rel) * 0x80u, 0x40);
                    at += join_watch_hex(out + at, cap - at,
                                         level + JOIN_VIEW_SLOTS + (size_t)(cur ^ rel) * 0x80u + 0x40u, 0x40);
                }
                if (w) {
                    join_grav_lock(w + 0x88 + (runtime & 0xffu) * 0x28u, 1);
                    unit = join_grav_lookup(w, runtime);
                    join_grav_lock(w + 0x88 + (runtime & 0xffu) * 0x28u, 0);
                }
                if (unit && join_read(unit, &uvt, 8)) {
                    uintptr_t b = 0;
                    uint64_t n68 = 0, n80 = 0;
                    const int active = uvt == (uintptr_t)X4P(JOIN_GRAV_ACTIVE_VT);
                    at += (size_t)snprintf(out + at, cap - at, " unit=%x u40=", (uint32_t)(X4R(uvt)));
                    at += join_watch_hex(out + at, cap - at, unit + 0x40, 0x28);
                    if (active) {
                        (void)join_grav_vector(unit + 0x68, &b, &n68);
                        (void)join_grav_vector(unit + 0x80, &b, &n80);
                        at += (size_t)snprintf(out + at, cap - at, " ua8=");
                        at += join_watch_hex(out + at, cap - at, unit + 0xa8, 0x20);
                        at += (size_t)snprintf(out + at, cap - at, " n=%llu:%llu", (unsigned long long)n68,
                                               (unsigned long long)n80);
                        /* the primary contacts as portable keys, sorted (bit 62: a runtime ID without a key),
                         * up to 64 */
                        uint64_t keys[64];
                        unsigned nk = 0;
                        if (join_grav_vector(unit + 0x68, &b, &n68) && n68 && n68 <= 64u &&
                            join_read((void *)b, join_grav_ids, (size_t)n68 * 8u)) {
                            for (uint64_t k = 0; k < n68; k++) {
                                unsigned klass;
                                uint64_t key = join_grav_ids[k] ? join_key(join_grav_ids[k], &klass) : 0;
                                keys[nk++] = key ? key : (join_grav_ids[k] | (1ull << 62));
                            }
                            qsort(keys, nk, 8, join_watch_key_cmp);
                        }
                        at += (size_t)snprintf(out + at, cap - at, " c=");
                        for (unsigned k = 0; k < nk && at + 20 < cap; k++) {
                            at += (size_t)snprintf(out + at, cap - at, "%s%llx", k ? "," : "",
                                                   (unsigned long long)keys[k]);
                        }
                    }
                } else {
                    at += (size_t)snprintf(out + at, cap - at, " unit=-");
                }
            }
            at += (size_t)snprintf(out + at, cap - at, "\r\n");
            if (!lvl && at + 16384u < cap) {
                /* JOIN_WATCHSPEC: where the subtree's view cache specification entries sit. Depth-first over
                 * the current view's published children into those with a count, up to 400 nodes; per node
                 * with entries of its own: key, vtable RVA, the subtree count, the pending flags, the list's
                 * count and up to 4 entries. */
                unsigned char *stack[96];
                unsigned sp = 0, nodes = 0, shown = 0;
                uint32_t total = 0;
                at += (size_t)snprintf(out + at, cap - at,
                                       "[X4LAN] NATIVE_GATE JOIN_WATCHSPEC side=%c tick=%llu id=%llx", side,
                                       (unsigned long long)tick, (unsigned long long)join_watch.portable[i]);
                stack[sp++] = level;
                while (sp && nodes < 400u && at + 512u < cap) {
                    unsigned char *o = stack[--sp], *list = NULL, *ents = NULL;
                    uint32_t c1e8 = 0, c1e0 = 0;
                    uint64_t lcap = 0, lcount = 0;
                    uintptr_t ovt = 0;
                    ++nodes;
                    (void)join_read(o, &ovt, 8);
                    (void)join_read(o + 0x1e8, &c1e8, 4);
                    (void)join_read(o + 0x1e0, &c1e0, 4);
                    if (join_read(o + 0xd8u, &list, 8) && list && join_read(list + 0x80, &lcap, 8) &&
                        join_read(list + 0x88, &lcount, 8) && lcount <= lcap) {
                        ents = list;
                        if (lcap != 4u && !join_read(list, &ents, 8)) {
                            ents = NULL;
                        }
                    } else {
                        lcount = 0;
                    }
                    total += (uint32_t)lcount;
                    if (lcount && shown < 64u) {
                        ++shown;
                        at += (size_t)snprintf(out + at, cap - at, " %llx/%x:%u:%x:%llu",
                                               (unsigned long long)join_watch_key(o),
                                               ovt >= (uintptr_t)image ? (uint32_t)(X4R(ovt)) : 0u, c1e8,
                                               c1e0, (unsigned long long)lcount);
                        for (uint64_t k = 0; k < lcount && k < 4u && ents; k++) {
                            uint32_t e4[4] = {0, 0, 0, 0};
                            uint64_t iv = 0;
                            if (!join_read(ents + k * 0x20u, e4, 16) ||
                                !join_read(ents + k * 0x20u + 16u, &iv, 8)) {
                                break;
                            }
                            at += (size_t)snprintf(out + at, cap - at, "%s%u.%x.%u.%u.%llx", k ? "," : "[",
                                                   e4[0], e4[1], e4[2], e4[3], (unsigned long long)iv);
                            if (k + 1u == lcount || k == 3u) {
                                at += (size_t)snprintf(out + at, cap - at, "]");
                            }
                        }
                    }
                    uintptr_t ch[2] = {0, 0};
                    if (c1e8 && join_read(o + JOIN_VIEW_SLOTS + (size_t)cur * 0x80u + 0x10u, ch, 16) &&
                        ch[1] >= ch[0] && (ch[1] - ch[0]) / 8u <= 4096u) {
                        for (uintptr_t q = ch[0]; q < ch[1] && sp < 96u; q += 8u) {
                            unsigned char *c = NULL;
                            uint32_t cc = 0;
                            if (join_read((void *)q, &c, 8) && c && join_read(c + 0x1e8, &cc, 4) && cc) {
                                stack[sp++] = c;
                            }
                        }
                    }
                }
                at += (size_t)snprintf(out + at, cap - at, " nodes=%u own=%u\r\n", nodes, total);
            }
            if (!lvl &&
                at +
                                2u * (JOIN_WATCH_RAW + JOIN_WATCH_RAW_REQ + JOIN_WATCH_RAW_MOV +
                                      JOIN_WATCH_RAW_AGENT + JOIN_WATCH_RAW_CMD + JOIN_WATCH_RAW_BEH) +
                                400u <
                        cap) {
                /* JOIN_WATCHRAW: the object's first bytes and those of what its fire request pointer holds,
                 * pointers raw */
                unsigned char *req = NULL;
                at += (size_t)snprintf(
                        out + at, cap - at,
                        "[X4LAN] NATIVE_GATE JOIN_WATCHRAW side=%c tick=%llu id=%llx obj=", side,
                        (unsigned long long)tick, (unsigned long long)join_watch.portable[i]);
                for (uint32_t o = 0; o < JOIN_WATCH_RAW; o += 64u) {
                    at += join_watch_hex(out + at, cap - at, level + o, 64);
                }
                at += (size_t)snprintf(out + at, cap - at, " req=");
                if (join_read(level + JOIN_WATCH_REQ, &req, 8) && req) {
                    for (uint32_t o = 0; o < JOIN_WATCH_RAW_REQ; o += 64u) {
                        at += join_watch_hex(out + at, cap - at, req + o, 64);
                    }
                } else {
                    at += (size_t)snprintf(out + at, cap - at, "-");
                }
                /* what the shoot controller's two heap pointers point at: per pointer its key (as a
                 * component), vtable RVA and first 0x80 bytes */
                if (req) {
                    for (unsigned k = 0; k < 2u; k++) {
                        unsigned char *pp = NULL;
                        uintptr_t pvt = 0;
                        at += (size_t)snprintf(out + at, cap - at, " r%x=", 0x90u + 8u * k);
                        if (!join_read(req + 0x90u + 8u * k, &pp, 8) || !pp) {
                            at += (size_t)snprintf(out + at, cap - at, "-");
                            continue;
                        }
                        (void)join_read(pp, &pvt, 8);
                        at += (size_t)snprintf(
                                out + at, cap - at, "%llx/%x:", (unsigned long long)join_watch_key(pp),
                                pvt >= (uintptr_t)image && X4R(pvt) < JOIN_FLIGHT_IMAGE ? (uint32_t)(X4R(pvt))
                                                                                        : 0u);
                        at += join_watch_hex(out + at, cap - at, pp, 64);
                        at += join_watch_hex(out + at, cap - at, pp + 64, 64);
                    }
                }
                /* JOIN_WATCHATT (after this row): the components in its attachment container, and what +0x238
                 * holds */
                char line[2400];
                size_t ln = 0;
                {
                    unsigned char *att = NULL, *p238 = NULL;
                    uintptr_t bk[2] = {0, 0};
                    uint32_t natt = 0;
                    ln = (size_t)snprintf(
                            line, sizeof(line),
                            "[X4LAN] NATIVE_GATE JOIN_WATCHATT side=%c tick=%llu id=%llx att=", side,
                            (unsigned long long)tick, (unsigned long long)join_watch.portable[i]);
                    if (join_read(level + 0xa0, &att, 8) && att && join_read(att + 0x08, bk, 16) &&
                        bk[1] >= bk[0] && (bk[1] - bk[0]) / 0x20u <= 64u) {
                        (void)join_read(att + 0x20, &natt, 4);
                        for (uintptr_t b = bk[0]; b < bk[1] && ln + 40 < sizeof(line); b += 0x20u) {
                            uintptr_t e[2] = {0, 0};
                            if (!join_read((void *)b, e, 16) || e[1] < e[0] || (e[1] - e[0]) / 8u > 64u) {
                                continue;
                            }
                            for (uintptr_t q = e[0]; q < e[1] && ln + 40 < sizeof(line); q += 8u) {
                                unsigned char *c = NULL;
                                if (join_read((void *)q, &c, 8) && c) {
                                    ln += (size_t)snprintf(line + ln, sizeof(line) - ln, "%llx,",
                                                           (unsigned long long)join_watch_key(c));
                                }
                            }
                        }
                    } else {
                        ln += (size_t)snprintf(line + ln, sizeof(line) - ln, "-");
                    }
                    ln += (size_t)snprintf(line + ln, sizeof(line) - ln, " n=%u p238=", natt);
                    if (join_read(level + 0x238, &p238, 8) && p238) {
                        unsigned char hx[0x40];
                        if (join_read(p238, hx, sizeof(hx))) {
                            for (unsigned k = 0; k < sizeof(hx) && ln + 4 < sizeof(line); k++) {
                                ln += (size_t)snprintf(line + ln, sizeof(line) - ln, "%02x", hx[k]);
                            }
                        }
                        ln += (size_t)snprintf(line + ln, sizeof(line) - ln, " p238key=%llx",
                                               (unsigned long long)join_watch_key(join_watch_live(p238)));
                    } else {
                        ln += (size_t)snprintf(line + ln, sizeof(line) - ln, "-");
                    }
                    /* The weapon frame takes the bone transform when the animation container has a skeleton,
                     * else the static connection transform. a208: the container's first 0x80 bytes; a48: the
                     * skeleton's vtable RVA and first 0x80 bytes; a48o: what the skeleton's first word points
                     * at (owner, key, vtable). */
                    unsigned char *a208 = NULL, *a48 = NULL, *a48o = NULL;
                    uintptr_t avt = 0, aovt = 0;
                    if (ln + 800u < sizeof(line)) {
                        ln += (size_t)snprintf(line + ln, sizeof(line) - ln, " a208=");
                    }
                    if (ln + 800u < sizeof(line) && join_read(level + 0x208, &a208, 8) && a208) {
                        unsigned char hx[0x80];
                        if (join_read(a208, hx, sizeof(hx))) {
                            for (unsigned k = 0; k < sizeof(hx) && ln + 4 < sizeof(line); k++) {
                                ln += (size_t)snprintf(line + ln, sizeof(line) - ln, "%02x", hx[k]);
                            }
                        }
                        ln += (size_t)snprintf(line + ln, sizeof(line) - ln, " a48=");
                        if (join_read(a208 + 0x48, &a48, 8) && a48 && join_read(a48, &avt, 8)) {
                            ln += (size_t)snprintf(line + ln, sizeof(line) - ln, "%x:",
                                                   avt >= (uintptr_t)image && X4R(avt) < JOIN_FLIGHT_IMAGE
                                                           ? (uint32_t)(X4R(avt))
                                                           : 0u);
                            if (join_read(a48, hx, sizeof(hx))) {
                                for (unsigned k = 0; k < sizeof(hx) && ln + 4 < sizeof(line); k++) {
                                    ln += (size_t)snprintf(line + ln, sizeof(line) - ln, "%02x", hx[k]);
                                }
                            }
                            ln += (size_t)snprintf(line + ln, sizeof(line) - ln, " a48o=");
                            if (join_read(a48, &a48o, 8) && a48o && join_read(a48o, &aovt, 8)) {
                                ln += (size_t)snprintf(
                                        line + ln, sizeof(line) - ln, "%llx/%x",
                                        (unsigned long long)join_watch_key(join_watch_live(a48o)),
                                        aovt >= (uintptr_t)image && X4R(aovt) < JOIN_FLIGHT_IMAGE
                                                ? (uint32_t)(X4R(aovt))
                                                : 0u);
                            } else {
                                ln += (size_t)snprintf(line + ln, sizeof(line) - ln, "-");
                            }
                        } else {
                            ln += (size_t)snprintf(line + ln, sizeof(line) - ln, "-");
                        }
                    } else if (ln + 800u < sizeof(line)) {
                        ln += (size_t)snprintf(line + ln, sizeof(line) - ln, "-");
                    }
                    if (ln >= sizeof(line)) {
                        ln = sizeof(line) - 1;
                    }
                }
                at += (size_t)snprintf(out + at, cap - at, " mov=");
                if (join_read(level + JOIN_WATCH_MOV, &req, 8) && req) {
                    for (uint32_t o = 0; o < JOIN_WATCH_RAW_MOV; o += 64u) {
                        at += join_watch_hex(out + at, cap - at, req + o, 64);
                    }
                } else {
                    at += (size_t)snprintf(out + at, cap - at, "-");
                }
                /* movp: the controller's qwords +0x70, +0x78 and +0x128 and 0x80 bytes of what each points at
                 */
                {
                    static const uint32_t at_off[3] = {0x70u, 0x78u, 0x128u};
                    at += (size_t)snprintf(out + at, cap - at, " movp=");
                    for (unsigned q = 0; q < 3u && req; q++) {
                        unsigned char *pp = NULL;
                        if (!join_read(req + at_off[q], &pp, 8)) {
                            continue;
                        }
                        at += (size_t)snprintf(out + at, cap - at, "%s%x:%llx:", q ? ";" : "", at_off[q],
                                               (unsigned long long)(uintptr_t)pp);
                        if ((uintptr_t)pp > 0x10000u && !((uintptr_t)pp & 7u)) {
                            at += join_watch_hex(out + at, cap - at, pp, 64);
                            at += join_watch_hex(out + at, cap - at, pp + 64, 64);
                        }
                    }
                }
                /* sel: the pathing selector; pblk: the first 0x340 bytes of the controller's pathing block,
                 * from which the transform refresh rebuilds the cached pose */
                {
                    unsigned char *pb = NULL;
                    uint32_t sel = 0;
                    (void)join_read(X4P(0x38f4ee4u), &sel, 4);
                    at += (size_t)snprintf(out + at, cap - at, " sel=%x pblk=", sel);
                    if (req && at + 2u * 0x340u + 64u < cap && join_read(req + 0x30, &pb, 8) &&
                        (uintptr_t)pb > 0x10000u && !((uintptr_t)pb & 7u)) {
                        for (uint32_t o = 0; o < 0x340u; o += 64u) {
                            at += join_watch_hex(out + at, cap - at, pb + o, 64);
                        }
                    } else {
                        at += (size_t)snprintf(out + at, cap - at, "-");
                    }
                }
                /* the Agent and the controller's command and probe block, pointers raw (a navigation or pilot
                 * controller only) */
                {
                    unsigned char *ctl = req, *agent = NULL, *cmd = NULL;
                    uintptr_t vt = 0;
                    const int nav = ctl && join_read(ctl, &vt, 8) &&
                                    ((vt = pslot_canonical_vtable(vt)) == (uintptr_t)X4P(JOIN_NAV_VTABLE) ||
                                     vt == (uintptr_t)X4P(PSLOT_VTABLE));
                    at += (size_t)snprintf(out + at, cap - at, " agent=");
                    if (nav && join_read(ctl + 0x40, &agent, 8) && agent) {
                        for (uint32_t o = 0; o < JOIN_WATCH_RAW_AGENT; o += 16u) {
                            at += join_watch_hex(out + at, cap - at, agent + o, 16);
                        }
                    } else {
                        at += (size_t)snprintf(out + at, cap - at, "-");
                    }
                    at += (size_t)snprintf(out + at, cap - at, " cmd=");
                    if (nav && join_read(ctl + 0x48, &cmd, 8) && cmd) {
                        for (uint32_t o = 0; o < JOIN_WATCH_RAW_CMD; o += 64u) {
                            at += join_watch_hex(out + at, cap - at, cmd + o, 64);
                        }
                    } else {
                        at += (size_t)snprintf(out + at, cap - at, "-");
                    }
                    /* beh=: the steering model's active behaviour (its vtable RVA, then its first
                     * JOIN_WATCH_RAW_BEH bytes, pointers raw) */
                    unsigned char *model = NULL, *beh = NULL;
                    uintptr_t mvt = 0, bvt = 0;
                    at += (size_t)snprintf(out + at, cap - at, " beh=");
                    if (agent && join_read(agent + JOIN_AGENT_MODEL, &model, 8) && model &&
                        join_read(model, &mvt, 8) && mvt == (uintptr_t)X4P(JOIN_STEER_VTABLE) &&
                        join_read(model + JOIN_STEER_BEHAVIOURS, &beh, 8) && beh && join_read(beh, &bvt, 8)) {
                        at += (size_t)snprintf(out + at, cap - at,
                                               "%x:", bvt >= (uintptr_t)image ? (uint32_t)(X4R(bvt)) : 0u);
                        for (uint32_t o = 0; o < JOIN_WATCH_RAW_BEH; o += 64u) {
                            at += join_watch_hex(out + at, cap - at, beh + o, 64);
                        }
                    } else if (mvt) {
                        /* another model */
                        at += (size_t)snprintf(out + at, cap - at, "-m%x",
                                               mvt >= (uintptr_t)image ? (uint32_t)(X4R(mvt)) : 0u);
                    } else {
                        at += (size_t)snprintf(out + at, cap - at, "-");
                    }
                    /* mdl=: the steering model's own 0x3a0 bytes; solv=: the Agent's motion solver as the
                     * FNV-1a 32 of each 0x400 bytes, its pointers made relative first (join_solver_fill). The
                     * constructor leaves bytes unset, so some chunks differ between two processes for good:
                     * read the chunks that change from equal to different. */
                    at += (size_t)snprintf(out + at, cap - at, " mdl=");
                    if (model && mvt == (uintptr_t)X4P(JOIN_STEER_VTABLE) && at + 0x3a0u * 2u + 64u < cap) {
                        for (uint32_t o = 0; o < 0x3a0u; o += 64u) {
                            at += join_watch_hex(out + at, cap - at, model + o,
                                                 0x3a0u - o < 64u ? 0x3a0u - o : 64u);
                        }
                    } else {
                        at += (size_t)snprintf(out + at, cap - at, "-");
                    }
                    at += (size_t)snprintf(out + at, cap - at, " solv=");
                    {
                        unsigned char *solver = NULL;
                        join_solver_rec *sr = &join_solver_scratch;
                        if (agent && join_read(agent + JOIN_AGENT_SOLVER, &solver, 8) && solver &&
                            at + 1024u < cap &&
                            (memset(sr, 0, offsetof(join_solver_rec, data)), join_solver_fill(sr, solver))) {
                            for (uint32_t o = 0; o < JOIN_SOLVER_BYTES; o += 0x400u) {
                                uint32_t h = 2166136261u;
                                const uint32_t n =
                                        JOIN_SOLVER_BYTES - o < 0x400u ? JOIN_SOLVER_BYTES - o : 0x400u;
                                for (uint32_t k = 0; k < n; k++) {
                                    h = (h ^ sr->data[o + k]) * 16777619u;
                                }
                                at += (size_t)snprintf(out + at, cap - at, "%08x", h);
                            }
                        } else {
                            at += (size_t)snprintf(out + at, cap - at, "-");
                        }
                    }
                }
                at += (size_t)snprintf(out + at, cap - at, "\r\n");
                if (at + ln + 4 < cap) {
                    memcpy(out + at, line, ln);
                    at += ln;
                    at += (size_t)snprintf(out + at, cap - at, "\r\n");
                }
                /* JOIN_WATCHANIM: the units of the weapon's skeleton, which X4 evaluates at the thread time
                 * for the bone transform; a unit moves toward its target at a limited rate. Per unit: group,
                 * index, the virtual base's offset and all 0x680 bytes (at most 8 units). */
                {
                    unsigned char *a208 = NULL, *sk = NULL;
                    uintptr_t gv[2] = {0, 0};
                    if (join_read(level + 0x208, &a208, 8) && a208 && join_read(a208 + 0x48, &sk, 8) && sk &&
                        join_read(sk + 0x10, gv, 16) && gv[1] >= gv[0] && (gv[1] - gv[0]) % 0x18u == 0 &&
                        (gv[1] - gv[0]) / 0x18u <= 16u) {
                        unsigned shown = 0;
                        for (uintptr_t g = gv[0]; g < gv[1] && shown < 8u; g += 0x18u) {
                            uintptr_t ub[2] = {0, 0};
                            if (!join_read((void *)g, ub, 16) || ub[1] < ub[0] || (ub[1] - ub[0]) % 0x680u) {
                                continue;
                            }
                            for (uintptr_t u = ub[0]; u < ub[1] && shown < 8u; u += 0x680u) {
                                if (at + 2u * 0x680u + 300u >= cap) {
                                    break;
                                }
                                unsigned char *vbt = NULL;
                                int32_t vbo = 0;
                                if (!join_read((void *)u, &vbt, 8) || !vbt || !join_read(vbt + 4, &vbo, 4)) {
                                    vbo = 0;
                                }
                                at += (size_t)snprintf(
                                        out + at, cap - at,
                                        "[X4LAN] NATIVE_GATE JOIN_WATCHANIM side=%c tick=%llu id=%llx group=%u unit=%u vbo=%d bytes=",
                                        side, (unsigned long long)tick,
                                        (unsigned long long)join_watch.portable[i],
                                        (unsigned)((g - gv[0]) / 0x18u), (unsigned)((u - ub[0]) / 0x680u),
                                        vbo);
                                for (uint32_t o = 0; o < 0x680u; o += 64u) {
                                    at += join_watch_hex(out + at, cap - at, (unsigned char *)u + o, 64);
                                }
                                at += (size_t)snprintf(out + at, cap - at, "\r\n");
                                ++shown;
                            }
                        }
                    }
                }
                /* JOIN_WATCHSEQ: the level's made part animation sequences as ANIS reads them, at most 48:
                 * the part, the queue, the unit's state key and pending trigger sources, the start time,
                 * three words */
                {
                    unsigned char *a208 = NULL;
                    uintptr_t sv[2] = {0, 0};
                    unsigned shown = 0;
                    if (join_read(level + 0x208, &a208, 8) && a208 && join_read(a208, sv, 16) &&
                        sv[1] >= sv[0] && (sv[1] - sv[0]) % 0x90u == 0 && (sv[1] - sv[0]) / 0x90u <= 4096u) {
                        for (uintptr_t q = sv[0]; q < sv[1] && shown < 48u && at + 400u < cap; q += 0x90u) {
                            join_anis_rec r;
                            uintptr_t unit = 0, pv[2] = {0, 0};
                            double start, w78, w80;
                            memset(&r, 0, sizeof(r));
                            if (!join_anis_read((unsigned char *)q, &r)) {
                                continue;
                            }
                            if (!join_read((unsigned char *)q + 0x50, &unit, 8) || !unit ||
                                !join_read((unsigned char *)unit + 0x40, pv, 16) || pv[1] < pv[0]) {
                                pv[0] = pv[1] = 0;
                            }
                            memcpy(&start, &r.start, 8);
                            memcpy(&w78, &r.w78, 8);
                            memcpy(&w80, &r.w80, 8);
                            at += (size_t)snprintf(
                                    out + at, cap - at,
                                    "[X4LAN] NATIVE_GATE JOIN_WATCHSEQ side=%c tick=%llu id=%llx level=%x part=%u stages=%u first=%u key=%llx sig=%x "
                                    "state=%llx next=%llx pending=%u start=%.17g w70=%llx w78=%.9g w80=%.9g flags=%x\r\n",
                                    side, (unsigned long long)tick,
                                    (unsigned long long)join_watch.portable[i], rva,
                                    (unsigned)((q - sv[0]) / 0x90u), r.stages, r.first,
                                    (unsigned long long)r.keys[0], r.sig, (unsigned long long)r.state,
                                    (unsigned long long)r.next, (unsigned)((pv[1] - pv[0]) / 8u), start,
                                    (unsigned long long)r.w70, w78, w80, r.flags);
                            ++shown;
                        }
                    }
                }
            }
            if (rva == JOIN_GRAV_SECTOR_VT) {
                break;
            }
            below = level;
            level = join_watch_live(parent);
        }
    }
    /* the transform publications of the watched objects since the last dump */
    {
        LONG n = join_pcf_n;
        if (n > (LONG)JOIN_PCF_ROWS) {
            n = (LONG)JOIN_PCF_ROWS;
        }
        for (LONG k = 0; k < n && at + 200 < cap; k++) {
            const join_pcf_row *r = &join_pcf_rows[k];
            at += (size_t)snprintf(
                    out + at, cap - at,
                    "[X4LAN] NATIVE_GATE JOIN_WATCHPCF side=%c tick=%llu at=%llu id=%llx site=%x flags=%x view=%u\r\n",
                    side, (unsigned long long)tick, (unsigned long long)r->tick,
                    (unsigned long long)join_watch.portable[r->watched], r->site, r->flags, r->view);
        }
        at += (size_t)snprintf(
                out + at, cap - at,
                "[X4LAN] NATIVE_GATE JOIN_WATCHPCF side=%c tick=%llu rows=%ld calls=%lld dropped=%lld sites=%x\r\n",
                side, (unsigned long long)tick, (long)n, (long long)join_pcf_calls,
                (long long)join_pcf_dropped, join_pcf_mask);
        InterlockedExchange(&join_pcf_n, 0);
    }
    /* JOIN_RPRT: the relative transforms handed to watched ships' linear models since the last dump */
    {
        LONG n = join_rprt_n;
        if (n > (LONG)JOIN_RPRT_ROWS) {
            n = (LONG)JOIN_RPRT_ROWS;
        }
        for (LONG k = join_rprt_shown; k < n && at + 700 < cap; k++) {
            const join_rprt_row *r = &join_rprt_rows[k];
            at += (size_t)snprintf(
                    out + at, cap - at,
                    "[X4LAN] NATIVE_GATE JOIN_RPRT side=%c tick=%llu at=%llu id=%llx thread=%u m=", side,
                    (unsigned long long)tick, (unsigned long long)r->tick,
                    (unsigned long long)join_watch.portable[r->watched], r->thread);
            at += join_watch_hex(out + at, cap - at, (const unsigned char *)r->m, sizeof(r->m));
            at += (size_t)snprintf(out + at, cap - at, " before=");
            at += join_watch_hex(out + at, cap - at, (const unsigned char *)r->before, 16);
            at += (size_t)snprintf(out + at, cap - at, " after=");
            at += join_watch_hex(out + at, cap - at, (const unsigned char *)r->after, 16);
            at += (size_t)snprintf(out + at, cap - at, "\r\n");
        }
        if (n > join_rprt_shown) {
            join_rprt_shown = n;
        }
        if (join_rprt_on) {
            at += (size_t)snprintf(
                    out + at, cap - at,
                    "[X4LAN] NATIVE_GATE JOIN_RPRT side=%c tick=%llu installed=%d calls=%lld rows=%ld\r\n",
                    side, (unsigned long long)tick, join_rprt_installed, (long long)join_rprt_calls,
                    (long)join_rprt_n);
        }
    }
    /* JOIN_WATCHACOS: the request checks' aim angles since the last dump (determinism/float/portable_math.h)
     */
    {
        LONG n = pmath_acos_n;
        if (n > (LONG)PMATH_ACOS_ROWS) {
            n = (LONG)PMATH_ACOS_ROWS;
        }
        for (LONG k = 0; k < n && at + 160 < cap; k++) {
            if (pmath_acos_rows[k].tick + 1u >= tick) { /* the steps since the last dump */
                at += (size_t)snprintf(
                        out + at, cap - at,
                        "[X4LAN] NATIVE_GATE JOIN_WATCHACOS side=%c tick=%llu at=%llu x=%08x r=%08x\r\n",
                        side, (unsigned long long)tick, (unsigned long long)pmath_acos_rows[k].tick,
                        pmath_acos_rows[k].x, pmath_acos_rows[k].r);
            }
        }
        at += (size_t)snprintf(
                out + at, cap - at,
                "[X4LAN] NATIVE_GATE JOIN_WATCHACOS side=%c tick=%llu rows=%ld dropped=%lld\r\n", side,
                (unsigned long long)tick, (long)n, (long long)pmath_acos_dropped);
        InterlockedExchange(&pmath_acos_n, 0);
    }
    /* JOIN_WATCHAIM: the aim points since the last dump (installed with JOIN_WATCHRULE) */
    {
        LONG n = join_aim_n;
        if (n > (LONG)JOIN_AIM_ROWS) {
            n = (LONG)JOIN_AIM_ROWS;
        }
        for (LONG k = 0; k < n && at + 400 < cap; k++) {
            const join_aim_row *r = &join_aim_rows[k];
            at += (size_t)snprintf(
                    out + at, cap - at,
                    "[X4LAN] NATIVE_GATE JOIN_WATCHAIM side=%c tick=%llu at=%llu target=%llx weapon=%llx "
                    "origin=%08x,%08x,%08x aim=%08x,%08x,%08x result=%u rot=",
                    side, (unsigned long long)tick, (unsigned long long)r->tick,
                    (unsigned long long)join_watch_key(r->target),
                    (unsigned long long)join_watch_key(r->weapon), r->origin[0], r->origin[1], r->origin[2],
                    r->aim[0], r->aim[1], r->aim[2], r->result);
            for (unsigned q = 0; q < 12u; q++) {
                at += (size_t)snprintf(out + at, cap - at, "%s%08x", q ? "," : "", r->rot[q]);
            }
            at += (size_t)snprintf(
                    out + at, cap - at,
                    " thread=%u now=%016llx sel=%u nav=%u refresh=%016llx cursor=%u cache=%08x,%08x,%08x,%08x sel2=%u flags=%x\r\n",
                    r->thread, (unsigned long long)r->now, r->sel, r->navok, (unsigned long long)r->refresh,
                    r->cursor, r->cache[0], r->cache[1], r->cache[2], r->cache[3], r->sel2, r->flags);
        }
        at += (size_t)snprintf(
                out + at, cap - at,
                "[X4LAN] NATIVE_GATE JOIN_WATCHAIM side=%c tick=%llu rows=%ld dropped=%lld installed=%d\r\n",
                side, (unsigned long long)tick, (long)n, (long long)join_aim_dropped, join_aim_installed);
        InterlockedExchange(&join_aim_n, 0);
    }
    /* JOIN_WATCHRULE: the line-of-fire rulings since the last dump (installed at the first dump) */
    {
        join_rule_install();
        LONG n = join_rule_n;
        if (n > (LONG)JOIN_RULE_ROWS) {
            n = (LONG)JOIN_RULE_ROWS;
        }
        for (LONG k = 0; k < n && at + 256 < cap; k++) {
            const join_rule_row *r = &join_rule_rows[k];
            at += (size_t)snprintf(
                    out + at, cap - at,
                    "[X4LAN] NATIVE_GATE JOIN_WATCHRULE side=%c tick=%llu at=%llu hit=%llx target=%llx shooter=%llx flag=%u result=%u\r\n",
                    side, (unsigned long long)tick, (unsigned long long)r->tick,
                    (unsigned long long)join_watch_key(r->hit), (unsigned long long)join_watch_key(r->target),
                    (unsigned long long)join_watch_key(r->shooter), r->flag, r->result);
        }
        at += (size_t)snprintf(
                out + at, cap - at,
                "[X4LAN] NATIVE_GATE JOIN_WATCHRULE side=%c tick=%llu rows=%ld calls=%lld dropped=%lld installed=%d\r\n",
                side, (unsigned long long)tick, (long)n, (long long)join_rule_calls,
                (long long)join_rule_dropped, join_rule_installed);
        InterlockedExchange(&join_rule_n, 0);
    }
    /* JOIN_GRAVB (with the watch): the radar worker's mapped bounds maps, per map its size and up to 32
     * entries. The player's radar update copies an ID's base entry into the write buffer, extends it by its
     * contacts and posts MappedBoundsChangedEvent when it differs from the read buffer's. */
    {
        unsigned char *w = join_grav_worker();
        uint32_t rsel = 0, wsel = 0;
        static const uint32_t maps[3] = {0x6e10u, 0x6e50u, 0x6e90u};
        (void)join_read(X4P(JOIN_GRAVB_READ), &rsel, 4);
        (void)join_read(X4P(JOIN_GRAVB_WRITE), &wsel, 4);
        for (unsigned m = 0; w && m < 3u && at + 4096 < cap; m++) {
            unsigned char *head = w + maps[m], *node = NULL;
            uint64_t size = 0;
            (void)join_read(head + 0x28, &size, 8);
            (void)join_read(head + 0x20, &node, 8);
            at += (size_t)snprintf(
                    out + at, cap - at,
                    "[X4LAN] NATIVE_GATE JOIN_GRAVB side=%c tick=%llu sel=%u:%u map=%x n=%llu e=", side,
                    (unsigned long long)tick, rsel, wsel, maps[m], (unsigned long long)size);
            for (uint64_t k = 0; k < size && k < 32u && node && node != head && at + 96 < cap; k++) {
                uint64_t key = 0, pk = 0;
                uint32_t v[3] = {0, 0, 0};
                unsigned klass;
                (void)join_read(node + 0x20, &key, 8);
                (void)join_read(node + 0x28, v, 12);
                pk = key ? join_key(key, &klass) : 0;
                at += (size_t)snprintf(out + at, cap - at, "%s%llx:%08x,%08x,%08x", k ? ";" : "",
                                       (unsigned long long)(pk ? pk : (key | (1ull << 62))), v[0], v[1],
                                       v[2]);
                node = join_gravb_next(head, node);
            }
            at += (size_t)snprintf(out + at, cap - at, "\r\n");
        }
    }
    if (side == 's' || side == 'k' || side == 't' || side == 'u' || side == 'v') {
        /* JOIN_REFWATCH: armed at the session's capture of T (s), at the joiner's admission before VIEWK (k)
         * and after T+1 (t), the threads started since every 10 steps */
        if (join_rw_at) {
            if (tick + 1u >= join_rw_at && (tick + 1u == join_rw_at || !((tick - join_watch.tick) % 10u))) {
                join_rw_arm(1);
            }
        } else if (side == 's' || side == 'k' || side == 't' || !((tick - join_watch.tick) % 10u)) {
            join_rw_arm(1);
        }
        if (at + 65536u < cap) {
            at += join_rw_rows_text(out + at, cap - at, side, tick);
        }
    }
    if (at) {
        crash_note_write(out, (int)at);
    }
    free(out);
}
