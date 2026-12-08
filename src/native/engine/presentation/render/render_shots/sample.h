/* Render shots, part: the step's table of shots, the ships drawn ahead that shots leave or
 * meet, and the step's sample (slot 10's entry). */

/* ---- The step's table ---- */

static uint32_t rshot_slot_of(const void *p) {
    uint64_t x = ((uint64_t)(uintptr_t)p >> 4) * 0x9e3779b97f4a7c15ULL;
    return (uint32_t)(x >> (64 - RSHOT_HASH_BITS));
}
static int rshot_lookup(unsigned gen, const void *object) {
    uint32_t h = rshot_slot_of(object);
    for (unsigned probe = 0; probe < RSHOT_HASH; probe++, h = (h + 1) & (RSHOT_HASH - 1)) {
        uint32_t v = rshot_hash[gen][h];
        if (!v) {
            return -1;
        }
        if (rshot_items[gen][v - 1].object == object) {
            return (int)(v - 1);
        }
    }
    return -1;
}
static void rshot_insert(unsigned gen, unsigned index) {
    uint32_t h = rshot_slot_of(rshot_items[gen][index].object);
    while (rshot_hash[gen][h]) {
        h = (h + 1) & (RSHOT_HASH - 1);
    }
    rshot_hash[gen][h] = index + 1;
}
/* The slot (1..N) whose ship fired it: the weapon and its parents up to the ship. */
static unsigned rshot_shooter_slot(unsigned char *bullet) {
    unsigned char *at = NULL;
    if (!sample_read(bullet + RSHOT_SHOOTER, &at, 8)) {
        return 0;
    }
    for (unsigned depth = 0; at && depth < 6; depth++) {
        for (unsigned j = 0; j < pilot_slot_count && j < PILOT_SLOTS; j++) {
            if (pilot_slots[j].object && pilot_slots[j].object == at) {
                return j + 1;
            }
        }
        if (!sample_read(at + RSHOT_PARENT, &at, 8)) {
            return 0;
        }
    }
    return 0;
}

/* ---- Shots and the ships drawn ahead ---- */

static void rshot_from(rshot_item *it, unsigned char *bullet) {
    unsigned char *at = NULL;
    if (!rahead_count || !sample_read(bullet + RSHOT_SHOOTER, &at, 8)) {
        return;
    }
    for (unsigned depth = 0; at && depth < 6; depth++) {
        const int k = rdisp_lookup(rdisp_gen, at);
        if (k >= 0 && rdisp_items[rdisp_gen][k].ahead) {
            it->from = rdisp_items[rdisp_gen][k].ahead;
            it->from_id = rdisp_items[rdisp_gen][k].id;
            return;
        }
        if (!sample_read(at + RSHOT_PARENT, &at, 8)) {
            return;
        }
    }
}
/* Once in a shot's life, from its first motion: the ship drawn ahead it will pass closest, within
 * RSHOT_BEND_FAR. */
static uint64_t rshot_aims, rshot_aimed;
static void rshot_to(rshot_item *it) {
    it->aimed = 1;
    ++rshot_aims;
    double best = RSHOT_BEND_FAR * RSHOT_BEND_FAR;
    for (unsigned i = 0; i < RAHEAD_SHIPS; i++) {
        const rahead_ship *a = &rahead_ships[i];
        if (!a->id || a->tick != stats.issued || a->parent != it->zone || i + 1u == it->from) {
            continue;
        }
        double rel[3], vel[3];
        for (unsigned j = 0; j < 3; j++) {
            rel[j] = (double)it->pose[j] - a->at[j];
            vel[j] = it->dp[j] - a->step[j];
        }
        const double vv = predict_dot3(vel, vel), tc = vv > 1e-6 ? -predict_dot3(rel, vel) / vv : 0.0;
        if (!(tc > 0)) {
            continue;
        }
        const double d2 = predict_dot3(rel, rel) - tc * tc * vv;
        if (d2 < best) {
            best = d2;
            it->to = (unsigned short)(i + 1u);
            it->to_id = a->id;
        }
    }
    rshot_aimed += it->to != 0;
}
static double rshot_bend_weight(const double rel[3], const double vel[3], double age, double lead);
static uint64_t rshot_ahead_from, rshot_ahead_to;
/* A shot that was at its ship and is gone: a hit. How far from that place on the drawn ship it was drawn (the
 * part of the lead the bend had not reached), beside the lead itself. */
static uint64_t rshot_hits;
static double rshot_hit_sum, rshot_hit_max, rshot_hit_lead;
static void rshot_ends(const rshot_item *items, unsigned count) {
    for (unsigned i = 0; i < count; i++) {
        const rshot_item *it = &items[i];
        const rahead_ship *to = it->seen || !it->motion ? NULL : rahead_at(it->to, it->to_id);
        if (!to || it->tick + 1u != stats.issued) {
            continue;
        }
        double rel[3], vel[3], lead[3];
        for (unsigned j = 0; j < 3; j++) {
            rel[j] = (double)it->pose[j] - (to->at[j] - to->step[j]);
            vel[j] = it->dp[j] - to->step[j];
        }
        const double vv = predict_dot3(vel, vel), tc = vv > 1e-6 ? -predict_dot3(rel, vel) / vv : -1.0;
        if (!(tc >= 0 && tc <= 1.5)) {
            continue; /* it ended elsewhere */
        }
        double d2 = predict_dot3(rel, rel) - tc * tc * vv;
        if (d2 > 60.0 * 60.0) {
            continue;
        }
        rahead_lead_of(to, 0.0, 1.0, lead);
        const double l = rdisp_norm3(lead), age = (double)(it->tick - it->first) + tc;
        const double off = l * (1.0 - rshot_bend_weight(rel, vel, age - tc, l));
        ++rshot_hits;
        rshot_hit_sum += off;
        rshot_hit_lead += l;
        if (off > rshot_hit_max) {
            rshot_hit_max = off;
        }
    }
}
static void rshot_reset(void) {
    rshot_valid = 0;
    rshot_count[0] = rshot_count[1] = 0;
}

/* ---- The step's sample ---- */

/* Slot 10 entry, right after rdisp_sample (stage 3's offset and, in a step frame, its sample). */
static void rshot_sample(void) {
    rshot_window = 0;
    if (!rshot_armed || !InterlockedCompareExchange(&rshot_active, 0, 0) || !stats.active || !rdisp_window) {
        if (!rdisp_render_frame) {
            rshot_note_count = 0;
        }
        return;
    }
    rshot_window = 1;
    rshot_s = rdisp_s_world;
    if (rdisp_render_frame) {
        /* The quick check: one live bullet of the zone 5 m aside (rdisp_override, swapped by rdisp_enter). */
        if (rshot_mode == RSHOT_PROBE && rshot_valid) {
            const rshot_item *items = rshot_items[rshot_gen];
            int done = 0;
            for (unsigned i = 0; i < rshot_count[rshot_gen] && !done; i++) {
                const rshot_item *it = &items[i];
                unsigned char *block = NULL;
                float now[16], pose[12];
                if (rshot_live(it->id) != it->object ||
                    !sample_read(rdisp_vc(it->object, rdisp_bank) + RDISP_VC_BLOCK, &block, 8) ||
                    block != it->block || !sample_read(block, now, 64) || memcmp(now, it->pose, 64)) {
                    continue;
                }
                for (unsigned r = 0; r < 4; r++) {
                    memcpy(pose + 3 * r, now + 4 * r, 12);
                }
                for (unsigned j = 0; j < 3; j++) {
                    pose[j] += (float)(RSHOT_PROBE_M * now[4 + j]);
                }
                if (rdisp_override(it->object, pose)) {
                    ++rshot_probe;
                    done = 1;
                } else {
                    ++rshot_probe_refused;
                }
            }
        }
        return;
    }
    /* A step frame: this step's noted bullets against the previous step's sample. */
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    const unsigned next = rshot_gen ^ 1, bank = rdisp_bank;
    unsigned n = 0;
    rshot_item *items = rshot_items[next];
    memset(rshot_hash[next], 0, sizeof(rshot_hash[next]));
    rshot_count[next] = 0;
    if (!rdisp_items_valid || !rdisp_zone || rdisp_last_tick != stats.issued || bank > 1) {
        ++rshot_sample_skip;
        rshot_note_count = 0;
        rshot_valid = 0;
        rshot_gen = next;
        return;
    }
    ++rshot_samples;
    for (unsigned c = 0; c < rshot_note_count; c++) {
        unsigned char *object = rshot_notes[c], *parent = NULL;
        if (rshot_lookup(next, object) >= 0) {
            continue; /* noted twice */
        }
        if (n >= RSHOT_ITEMS) {
            ++rshot_capped;
            break;
        }
        rshot_item *it = &items[n];
        uint64_t id = 0;
        if (!sample_read(object + RDISP_ID, &id, 8) || rshot_live(id) != object) {
            ++rshot_dead;
            continue;
        }
        if (rradar_vt(object) != RSHOT_VTABLE) {
            ++rshot_not_bullet;
            continue;
        }
        unsigned char *vc = rdisp_vc(object, bank);
        /* The camera's zone, or another zone of the sector in stage 3's reach (rdisp_sample_far): a fight a
         * few kilometres off is in a zone of its own. */
        const rdisp_xf *zxf = NULL;
        if (!sample_read(vc, &parent, 8) || (parent != rdisp_zone && !(zxf = rdisp_far_zone(parent)))) {
            ++rshot_elsewhere;
            continue;
        }
        if (!sample_read(vc + RDISP_VC_BLOCK, &it->block, 8) || !it->block || ((uintptr_t)it->block & 15) ||
            !sample_read(it->block, it->pose, 64) || !rdisp_finite(it->pose)) {
            ++rshot_no_block;
            continue;
        }
        if (zxf) {
            if (!rdisp_far_within(zxf, it->pose, RDISP_FAR_M)) {
                ++rshot_elsewhere;
                continue;
            }
            ++rdisp_far_shots;
        }
        it->object = object;
        it->zone = parent;
        it->id = id;
        it->tick = stats.issued;
        it->first = stats.issued;
        it->motion = it->snap = it->aimed = it->seen = 0;
        it->own = 0;
        it->from = it->to = 0;
        it->from_id = it->to_id = 0;
        memset(it->dp, 0, sizeof(it->dp));
        memset(it->w, 0, sizeof(it->w));
        int k = rshot_valid ? rshot_lookup(rshot_gen, object) : -1;
        if (k >= 0) {
            rshot_item *p = &rshot_items[rshot_gen][k];
            if (p->id == id) {
                p->seen = 1;
            }
            if (p->id != id || p->zone != parent) {
                ++rshot_reparented;
                k = -1;
            } /* another zone: other coordinates, no motion from it */
            else {
                it->first = p->first;
                it->own = p->own;
                it->aimed = p->aimed;
                it->from = p->from;
                it->to = p->to;
                it->from_id = p->from_id;
                it->to_id = p->to_id;
                const uint64_t gap = stats.issued - p->tick;
                if (gap >= 1 && gap <= RSHOT_GAP && memcmp(p->pose, it->pose, 64)) {
                    rdisp_xf a, b;
                    rdisp_xf_from(p->pose, &a);
                    rdisp_xf_from(it->pose, &b);
                    rdisp_motion_of(&a, &b, it->dp, it->w);
                    for (unsigned j = 0; j < 3; j++) {
                        it->dp[j] /= (double)gap;
                        it->w[j] /= (double)gap;
                    }
                    if (rdisp_norm3(it->dp) > RDISP_SNAP_POSITION || rdisp_norm3(it->w) > RDISP_SNAP_ANGLE) {
                        it->snap = 1;
                        ++rshot_snaps;
                    } else {
                        it->motion = 1;
                        ++rshot_moved;
                    }
                }
            }
        }
        if (k < 0) {
            ++rshot_first;
            it->own = rshot_shooter_slot(object);
            if (!it->own) {
                rshot_from(it, object);
            }
        }
        if (rahead_count && it->motion && !it->aimed) {
            rshot_to(it);
        }
        rshot_insert(next, n);
        ++n;
    }
    if (rahead_count && rshot_valid) {
        rshot_ends(rshot_items[rshot_gen], rshot_count[rshot_gen]);
    }
    rshot_note_count = 0;
    rshot_count[next] = n;
    rshot_gen = next;
    rshot_valid = 1;
    rshot_tick = stats.issued;
    if (n > rshot_items_max) {
        rshot_items_max = n;
    }
    QueryPerformanceCounter(&t1);
    rshot_sample_us = rf_us(t1.QuadPart - t0.QuadPart);
    rshot_sample_us_sum += rshot_sample_us;
    if (rshot_sample_us > rshot_sample_us_max) {
        rshot_sample_us_max = rshot_sample_us;
    }
}
