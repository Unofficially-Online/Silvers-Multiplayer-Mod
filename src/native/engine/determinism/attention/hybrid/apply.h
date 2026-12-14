/* Hybrid sectors, part: the admitted records' check, the receipt and the proxies. */

/* ---- Apply (every client, the admitted records) ---- */

static int hyb_hex_byte(const char *s, unsigned char *out) {
    unsigned v = 0;
    for (unsigned i = 0; i < 2; i++) {
        char c = s[i];
        unsigned d = c >= '0' && c <= '9'   ? (unsigned)(c - '0')
                     : c >= 'a' && c <= 'f' ? (unsigned)(c - 'a' + 10)
                                            : 16u;
        if (d > 15) {
            return 0;
        }
        v = v * 16 + d;
    }
    *out = (unsigned char)v;
    return 1;
}
/* One admitted entry on a client that does not own the sector: the member's published pose, compared
 * with the local copy. Status only. */
static void hyb_proxy(const unsigned char *entry, uint32_t state) {
    uint64_t key;
    uint32_t parent;
    int32_t position[3];
    memcpy(&key, entry, 8);
    memcpy(&parent, entry + 8, 4);
    memcpy(position, entry + 12, 12);
    hyb_member *m = hyb_member_find(key);
    if (!m) {
        ++hyb_proxy_unknown;
        return;
    }
    m->proxied = 1;
    m->published = state;
    m->parent = parent;
    memcpy(m->position, position, sizeof(position));
    ++hyb_proxy_hits;
    uint64_t id = 0;
    hyb_pose pose;
    if (m->gone || !read_local(m->object + 8, &id, 8) || id != m->runtime ||
        !hyb_read_pose(m->object, &pose)) {
        ++hyb_proxy_unread;
        return;
    }
    if (pose.parent != parent) {
        ++hyb_proxy_parent;
        return;
    }
    double d2 = 0;
    for (unsigned i = 0; i < 3; i++) {
        double d = pose.p[i] - position[i] / 1000.0;
        d2 += d * d;
    }
    const double error = sqrt(d2);
    hyb_err_sum += error;
    ++hyb_err_n;
    if (error > hyb_err_max) {
        hyb_err_max = error;
    }
}
/* gate.hybrid_apply(tick, clients, payloads): the admitted 'hybrid' sections of every slot, comma separated
 * ('' for none); the receipt for the declared state. A record that is not acceptable stops the gate at its
 * next tick on every client alike (the admitted blobs are the same everywhere) and the receipt names it;
 * 0 (nil) only for malformed arguments. */
static int hyb_record_check(unsigned k, const unsigned char *bytes, size_t length, uint64_t tick,
                            const char **why) {
    *why = "record_shape";
    if (length < HYB_HEADER || length > HYB_RECORD_MAX) {
        return 0;
    }
    if (!hyb_active || k >= HYB_SLOTS || !((hyb_owned >> k) & 1u)) {
        *why = "record_slot";
        return 0;
    }
    const unsigned count = bytes[24];
    uint32_t state;
    uint64_t sector;
    memcpy(&state, bytes + 2, 4);
    memcpy(&sector, bytes + 6, 8);
    if (bytes[0] != HYB_VERSION || bytes[1] || count > HYB_POSES_MAX ||
        length != HYB_HEADER + count * HYB_ENTRY) {
        return 0;
    }
    if (sector != hyb_sector_key[k]) {
        *why = "record_sector";
        return 0;
    }
    if (state < hyb_started || state >= tick || state <= hyb_last_state[k]) {
        *why = "record_tick";
        return 0;
    }
    return 1;
}
static int hyb_apply_text(uint64_t tick, unsigned clients, const char *payloads, char *out, size_t cap) {
    if (!hyb_armed || !payloads || clients < 1 || clients > GATE_CLIENTS_MAX || tick <= hyb_applied_tick) {
        return 0;
    }
    unsigned char bytes[GATE_CLIENTS_MAX][HYB_RECORD_MAX];
    size_t lengths[GATE_CLIENTS_MAX];
    const char *at = payloads, *why = NULL;
    for (unsigned k = 0; k < clients;
         k++) { /* parse everything first: a malformed argument changes nothing */
        const size_t n = strcspn(at, ",");
        lengths[k] = n / 2;
        if (n % 2 || n / 2 > HYB_RECORD_MAX) {
            if (!why) {
                why = "record_shape";
            }
            lengths[k] = 0;
        } else {
            for (size_t i = 0; i < n / 2; i++) {
                if (!hyb_hex_byte(at + 2 * i, &bytes[k][i])) {
                    return 0;
                }
            }
        }
        at += n;
        if (k + 1 < clients) {
            if (*at != ',') {
                return 0;
            }
            ++at;
        }
    }
    if (*at) {
        return 0;
    }
    hyb_applied_tick = tick;
    uint64_t fold = 0;
    unsigned records = 0, entries = 0;
    for (unsigned k = 0; k < clients && !why; k++) {
        if (!lengths[k]) {
            if (hyb_active && k < HYB_SLOTS && ((hyb_owned >> k) & 1u) && tick > hyb_started + HYB_GRACE) {
                ++hyb_missing;
            }
            continue;
        }
        if (!hyb_record_check(k, bytes[k], lengths[k], tick, &why)) {
            break;
        }
        why = NULL;
        const unsigned count = bytes[k][24];
        uint32_t state;
        memcpy(&state, bytes[k] + 2, 4);
        hyb_last_state[k] = state;
        ++hyb_records_in[k];
        ++records;
        entries += count;
        hyb_entries_in += count;
        fold = lockstep_mix(fold ^ lockstep_seed(HYB_DOMAIN, tick, k + 1u, lengths[k],
                                                 hyb_bytes_hash(bytes[k], lengths[k], 0xcbf29ce484222325ULL),
                                                 0));
        if (k + 1 != hyb_local) {
            for (unsigned e = 0; e < count; e++) {
                hyb_proxy(bytes[k] + HYB_HEADER + HYB_ENTRY * e, state);
            }
        }
    }
    int w;
    if (why) {
        hyb_fail(why);
        w = snprintf(out, cap, "HYB_1|%llu|refused|%s", (unsigned long long)tick, why);
    } else {
        w = snprintf(out, cap, "HYB_1|%llu|%u|%u|%llu|%016llx", (unsigned long long)tick, records, entries,
                     (unsigned long long)hyb_missing, (unsigned long long)fold);
    }
    return w > 0 && (size_t)w < cap ? w : 0;
}
