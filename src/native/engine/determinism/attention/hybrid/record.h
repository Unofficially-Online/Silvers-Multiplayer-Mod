/* Hybrid sectors, part: the owner's record: quantized poses and their digest. */

/* ---- The owner's record ---- */

static int32_t hyb_i32(double v, double scale) {
    double x = floor(v * scale + 0.5);
    return x > 2147483647.0 ? INT32_MAX : x < -2147483647.0 ? -INT32_MAX : (int32_t)x;
}
static int16_t hyb_i16(double v, double scale) {
    double x = floor(v * scale + 0.5);
    return (int16_t)(x > 32767.0 ? 32767 : x < -32767.0 ? -32767 : (int)x);
}
/* Unit quaternion (x,y,z,w; w >= 0) of the matrix whose columns are the axis rows r[0..2], r[3..5], r[6..8].
 */
static void hyb_quaternion(const double r[9], double q[4]) {
    const double m00 = r[0], m01 = r[3], m02 = r[6], m10 = r[1], m11 = r[4], m12 = r[7], m20 = r[2],
                 m21 = r[5], m22 = r[8];
    const double trace = m00 + m11 + m22;
    double s;
    if (trace > 0) {
        s = sqrt(trace + 1.0) * 2;
        q[3] = 0.25 * s;
        q[0] = (m21 - m12) / s;
        q[1] = (m02 - m20) / s;
        q[2] = (m10 - m01) / s;
    } else if (m00 > m11 && m00 > m22) {
        s = sqrt(1.0 + m00 - m11 - m22) * 2;
        q[3] = (m21 - m12) / s;
        q[0] = 0.25 * s;
        q[1] = (m01 + m10) / s;
        q[2] = (m02 + m20) / s;
    } else if (m11 > m22) {
        s = sqrt(1.0 + m11 - m00 - m22) * 2;
        q[3] = (m02 - m20) / s;
        q[0] = (m01 + m10) / s;
        q[1] = 0.25 * s;
        q[2] = (m12 + m21) / s;
    } else {
        s = sqrt(1.0 + m22 - m00 - m11) * 2;
        q[3] = (m10 - m01) / s;
        q[0] = (m02 + m20) / s;
        q[1] = (m12 + m21) / s;
        q[2] = 0.25 * s;
    }
    double n = sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (!(n > 0) || !isfinite(n)) {
        q[0] = q[1] = q[2] = 0;
        q[3] = 1;
        return;
    }
    for (unsigned i = 0; i < 4; i++) {
        q[i] /= n;
    }
    if (q[3] < 0) {
        for (unsigned i = 0; i < 4; i++) {
            q[i] = -q[i];
        }
    }
}
static void hyb_entry(uint64_t key, const hyb_pose *p, unsigned char out[HYB_ENTRY]) {
    double q[4];
    hyb_quaternion(p->r, q);
    memcpy(out, &key, 8);
    memcpy(out + 8, &p->parent, 4);
    for (unsigned i = 0; i < 3; i++) {
        int32_t v = hyb_i32(p->p[i], 1000.0);
        memcpy(out + 12 + 4 * i, &v, 4);
    }
    for (unsigned i = 0; i < 3; i++) {
        int16_t v = hyb_i16(q[i], 32767.0);
        memcpy(out + 24 + 2 * i, &v, 2);
    }
    for (unsigned i = 0; i < 3; i++) {
        int16_t v = hyb_i16(p->v[i], 4.0);
        memcpy(out + 30 + 2 * i, &v, 2);
    }
}
static uint64_t hyb_bytes_hash(const unsigned char *p, size_t n, uint64_t h) {
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 0x100000001b3ULL;
    }
    return h;
}
/* The owner's mover pass: the digest of every own mover and the next entries of the round robin. A mover
 * no longer below the sector (or gone) is a boundary crossing: counted, dropped from the pass. */
static void hyb_build(uint64_t tick) {
    unsigned char after[HYB_POSES_MAX][HYB_ENTRY], before[HYB_POSES_MAX][HYB_ENTRY];
    unsigned na = 0, nb = 0, live = 0, own = 0;
    uint64_t digest = 0xcbf29ce484222325ULL;
    for (unsigned i = 0; i < hyb_member_count; i++) {
        hyb_member *m = &hyb_members[i];
        if (m->sector + 1u != hyb_local || !m->mover || m->gone) {
            continue;
        }
        ++own;
        uint64_t id = 0;
        hyb_pose pose;
        unsigned char entry[HYB_ENTRY];
        if (!read_local(m->object + 8, &id, 8) || id != m->runtime || hyb_inside(m->object) != hyb_local) {
            m->gone = 1;
            ++hyb_left;
            continue;
        }
        if (!hyb_read_pose(m->object, &pose)) {
            ++hyb_pose_misses;
            continue;
        }
        hyb_entry(m->key, &pose, entry);
        digest = hyb_bytes_hash(entry, HYB_ENTRY, digest);
        ++live;
        if (m->key > hyb_cursor_key) {
            if (na < hyb_poses) {
                memcpy(after[na++], entry, HYB_ENTRY);
            }
        } else if (nb < hyb_poses) {
            memcpy(before[nb++], entry, HYB_ENTRY);
        }
    }
    unsigned n = 0;
    for (unsigned i = 0; i < na && n < hyb_poses; i++) {
        memcpy(hyb_record + HYB_HEADER + HYB_ENTRY * n++, after[i], HYB_ENTRY);
    }
    for (unsigned i = 0; i < nb && n < hyb_poses; i++) {
        memcpy(hyb_record + HYB_HEADER + HYB_ENTRY * n++, before[i], HYB_ENTRY);
    }
    const uint32_t tick32 = (uint32_t)tick;
    const uint16_t movers = (uint16_t)(live > 65535u ? 65535u : live);
    const uint64_t key = hyb_sector_key[hyb_local - 1];
    hyb_record[0] = HYB_VERSION;
    hyb_record[1] = 0;
    memcpy(hyb_record + 2, &tick32, 4);
    memcpy(hyb_record + 6, &key, 8);
    memcpy(hyb_record + 14, &movers, 2);
    memcpy(hyb_record + 16, &digest, 8);
    hyb_record[24] = (unsigned char)n;
    hyb_record_entries = n;
    hyb_record_tick = tick;
    hyb_digest = digest;
    hyb_movers_live = live;
    hyb_movers_own = own;
    ++hyb_built;
}
/* gate.hybrid_frame(tick): after the latch of every admitted frame. */
static int hyb_frame(uint64_t tick) {
    if (!hyb_armed || GetCurrentThreadId() != ui_thread || tick != stats.issued) {
        hyb_fail("frame_guard");
        return 0;
    }
    if (!hyb_active || !hyb_check()) {
        return 1;
    }
    const uint64_t since = hyb_qpc_us();
    if (!hyb_scanned) {
        hyb_scanned = 1;
        if (!hyb_scan()) {
            return 1;
        }
        hyb_scan_us = hyb_qpc_us() - since;
    }
    if (hyb_owner()) {
        hyb_build(tick);
    }
    const uint64_t spent = hyb_qpc_us() - since;
    hyb_frame_us = spent;
    if (spent > hyb_frame_us_max && hyb_built > 1) {
        hyb_frame_us_max = spent;
    }
    return 1;
}
static const char hyb_hexdigits[] = "0123456789abcdef";
/* gate.hybrid_proposal(tick, budget hex characters): this client's record for the report tick. */
static int hyb_proposal_text(uint64_t tick, unsigned budget_hex, char *out, size_t cap) {
    if (!hyb_active || !hyb_owner() || !hyb_check()) {
        return 0;
    }
    if (tick == hyb_proposal_tick) {
        size_t n = strlen(hyb_proposal_hex);
        if (!n || n + 1 > cap) {
            return 0;
        }
        memcpy(out, hyb_proposal_hex, n + 1);
        return (int)n;
    }
    if (hyb_record_tick != tick) {
        return 0;
    }
    hyb_proposal_tick = tick;
    hyb_proposal_hex[0] = 0;
    const unsigned budget = budget_hex / 2;
    if (budget < HYB_HEADER) {
        ++hyb_squeezed;
        return 0;
    }
    unsigned m = hyb_record_entries;
    const unsigned fit = (budget - HYB_HEADER) / HYB_ENTRY;
    if (m > fit) {
        m = fit;
        ++hyb_squeezed;
    }
    const unsigned length = HYB_HEADER + m * HYB_ENTRY;
    if (2 * length + 1 > cap || 2 * length + 1 > sizeof(hyb_proposal_hex)) {
        return 0;
    }
    hyb_record[24] = (unsigned char)m;
    for (unsigned i = 0; i < length; i++) {
        hyb_proposal_hex[2 * i] = hyb_hexdigits[hyb_record[i] >> 4];
        hyb_proposal_hex[2 * i + 1] = hyb_hexdigits[hyb_record[i] & 15];
    }
    hyb_proposal_hex[2 * length] = 0;
    memcpy(out, hyb_proposal_hex, 2 * length + 1);
    if (m) {
        memcpy(&hyb_cursor_key, hyb_record + HYB_HEADER + HYB_ENTRY * (m - 1), 8);
    }
    ++hyb_proposed;
    hyb_entries_out += m;
    hyb_bytes_sum += length + 2;
    if (length + 2 > hyb_bytes_max) {
        hyb_bytes_max = length + 2;
    }
    return (int)(2 * length);
}
