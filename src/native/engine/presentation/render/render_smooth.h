/* Render smooth watch (diagnostic, off by default): which things on screen move in every drawn frame.
 * X4 draws more frames than the 30 steps a second; this tells which objects still move only once a step.
 * Each step it samples the simulated poses; each frame it compares what is drawn with the last frame, by
 * category: the camera's move and turn, its zone, far zones, the camera's chain, and bullets.
 * Turn on: native_gate_render_smooth_watch = true (needs native_gate_render_rng_split).
 * Limits: reads only; up to 384 moving objects a category. Read the rows with tools/dev/render_smooth.py.
 * History: docs/native/history/render_smooth.md */

/* Entry points (the Lua surface is presentation/render/lua/render_display_lua.h).
 *   rsm_arm(on)                       gate.render_smooth: any time (UI thread)
 *   rsm_sample()                      render_rng.h: slot 10's entry of a step frame, before the layers
 *   rsm_frame()                       players/slots/pilot_present.h pres_render_call: before X4's slot 10
 *   rsm_status(out, capacity, part)   gate.render_smooth_status(part): part 0 the
 *                                     RENDER_SMOOTH row, parts 1..RSM_CATS one RENDER_SMOOTH_CAT row each */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_render_smooth_watch   diagnostic, off */

/* ---- Limits and categories ---- */

#define RSM_ITEMS 4096u
#define RSM_HASH_BITS 13u
#define RSM_HASH (1u << RSM_HASH_BITS)
#define RSM_ZONES 4096u
#define RSM_NEAR_PER 256u
/* the display layers' reach (RDISP_FAR_M): farther objects are not moved between the steps, by design */
#define RSM_FAR_M 30000.0
#define RSM_FAR_ZONE_M 400000.0 /* a zone whose origin is farther than this is not walked */
#define RSM_TRACK 384u
#define RSM_BINS 33u
#define RSM_GAP_MS 250u
#define RSM_MOVE_M 0.001
#define RSM_MOVE_RAD 0.0001
enum {
    RSM_CAMT,
    RSM_CAMR,
    RSM_ZONE,
    RSM_FAR,
    RSM_NEAR,
    RSM_SHOT,
    RSM_CATS
};
static const char *const rsm_names[RSM_CATS] = {"cam_move", "cam_turn", "zone", "far", "near", "shot"};
typedef struct {
    uint64_t frames, still_frames, n, still, back, hist[RSM_BINS + 1];
    double err2, share_max, m_max, mrad_max;
} rsm_cat;
typedef struct {
    unsigned char *object, *parent;
    uint64_t id, drawn_seq;
    float sim[16], drawn[16];
    double dp[3], step_m, step_rad, dist;
    unsigned char cat, moving, turning, tracked, drawn_valid;
} rsm_obj;

/* ---- State (the MoveWorker; rsm_arm and rsm_status on the UI thread) ---- */

static int rsm_armed, rsm_valid;
static rsm_obj rsm_objs[2][RSM_ITEMS];
static uint32_t rsm_hash[2][RSM_HASH];
static unsigned rsm_count[2], rsm_gen, rsm_bank, rsm_tracked[RSM_CATS], rsm_objs_max;
static rsm_cat rsm_cats[RSM_CATS];
static unsigned char rsm_bytes[RDISP_CHAIN_MAX * RDISP_ENTRY];
/* the camera */
static struct {
    int valid, moving, turning, drawn_valid;
    unsigned char *camera, *zone;
    unsigned zi;
    rdisp_xf sim;
    double dp[3], step_m, step_rad, sector[3];
    float drawn[16];
    uint64_t drawn_seq;
} rsm_cam;
/* the frames */
static uint64_t rsm_seq, rsm_frames[3], rsm_measured, rsm_clock_stalls, rsm_tick = UINT64_MAX;
static int rsm_have_last;
static double rsm_last_d, rsm_adv_sum;
static int64_t rsm_last_qpc;
static uint64_t rsm_samples, rsm_sample_fail, rsm_no_zone, rsm_capped, rsm_reparented, rsm_bank_changed,
        rsm_zones_seen, rsm_zones_far, rsm_shots_out;
static uint64_t rsm_sample_us, rsm_sample_us_sum, rsm_sample_us_max, rsm_frame_us, rsm_frame_us_sum,
        rsm_frame_us_max, rsm_frame_calls;

/* ---- The object table ---- */

static void rsm_reset(void) {
    rsm_valid = 0;
    rsm_cam.valid = 0;
    rsm_cam.drawn_valid = 0;
    rsm_count[0] = rsm_count[1] = 0;
    rsm_have_last = 0;
}
static uint32_t rsm_slot_of(const void *p) {
    uint64_t x = ((uint64_t)(uintptr_t)p >> 4) * 0x9e3779b97f4a7c15ULL;
    return (uint32_t)(x >> (64 - RSM_HASH_BITS));
}
static int rsm_lookup(unsigned gen, const void *object) {
    uint32_t h = rsm_slot_of(object);
    for (unsigned probe = 0; probe < RSM_HASH; probe++, h = (h + 1) & (RSM_HASH - 1)) {
        uint32_t v = rsm_hash[gen][h];
        if (!v) {
            return -1;
        }
        if (rsm_objs[gen][v - 1].object == object) {
            return (int)(v - 1);
        }
    }
    return -1;
}
static void rsm_insert(unsigned gen, unsigned index) {
    uint32_t h = rsm_slot_of(rsm_objs[gen][index].object);
    while (rsm_hash[gen][h]) {
        h = (h + 1) & (RSM_HASH - 1);
    }
    rsm_hash[gen][h] = index + 1;
}

/* ---- The step's sample ---- */

/* One object of the step's sample: its simulated pose in its cached parent (parent NULL: whatever it is), its
 * step from the previous sample, its distance from the camera when its parent's pose in the sector is known.
 */
static void rsm_add(unsigned next, unsigned *n, unsigned char *object, unsigned char *parent, unsigned cat,
                    const rdisp_xf *pxf) {
    if (!object) {
        return;
    }
    if (*n >= RSM_ITEMS) {
        ++rsm_capped;
        return;
    }
    rsm_obj *o = &rsm_objs[next][*n];
    unsigned char *vc = rdisp_vc(object, rsm_bank), *p = NULL, *block = NULL;
    if (!sample_read(vc, &p, 8) || (parent && p != parent) || !sample_read(vc + RDISP_VC_BLOCK, &block, 8) ||
        !block || ((uintptr_t)block & 15) || !sample_read(block, o->sim, 64) || !rdisp_finite(o->sim) ||
        !sample_read(object + RDISP_ID, &o->id, 8)) {
        return;
    }
    if (rsm_lookup(next, object) >= 0) {
        return;
    }
    o->object = object;
    o->parent = p;
    o->cat = (unsigned char)cat;
    o->moving = o->turning = o->tracked = o->drawn_valid = 0;
    o->drawn_seq = 0;
    o->dist = 0;
    o->step_m = o->step_rad = 0;
    memset(o->dp, 0, sizeof(o->dp));
    if (pxf) {
        double d2 = 0;
        for (unsigned j = 0; j < 3; j++) {
            const double at = (double)o->sim[0] * pxf->r[j] + (double)o->sim[1] * pxf->r[3 + j] +
                              (double)o->sim[2] * pxf->r[6 + j] + pxf->t[j] - rsm_cam.sector[j];
            d2 += at * at;
        }
        o->dist = sqrt(d2);
    }
    const int k = rsm_valid ? rsm_lookup(rsm_gen, object) : -1;
    if (k >= 0) {
        const rsm_obj *q = &rsm_objs[rsm_gen][k];
        if (q->id == o->id && q->parent == p) {
            memcpy(o->drawn, q->drawn, 64);
            o->drawn_valid = q->drawn_valid;
            o->drawn_seq = q->drawn_seq;
            /* Not followed in the previous step because it stood: every frame since drew it at that step's
             * pose. */
            if (!q->tracked && !q->moving && !q->turning) {
                memcpy(o->drawn, q->sim, 64);
                o->drawn_valid = 1;
                o->drawn_seq = rsm_seq;
            }
            if (memcmp(q->sim, o->sim, 64)) {
                rdisp_xf a, b;
                double w[3];
                rdisp_xf_from(q->sim, &a);
                rdisp_xf_from(o->sim, &b);
                rdisp_motion_of(&a, &b, o->dp, w);
                o->step_m = rdisp_norm3(o->dp);
                o->step_rad = rdisp_norm3(w);
                if (o->step_m <= RDISP_SNAP_POSITION && o->step_rad <= RDISP_SNAP_ANGLE) {
                    o->moving = o->step_m > RSM_MOVE_M;
                    o->turning = o->step_rad > RSM_MOVE_RAD;
                }
            }
        } else if (q->id == o->id) {
            ++rsm_reparented;
        }
    }
    if ((o->moving || o->turning) && rsm_tracked[cat] < RSM_TRACK &&
        ((cat != RSM_FAR && cat != RSM_SHOT) || (o->dist > 0 && o->dist < RSM_FAR_M))) {
        o->tracked = 1;
        ++rsm_tracked[cat];
    }
    rsm_insert(next, *n);
    ++*n;
}
static int rsm_children(unsigned char *object, unsigned char **begin, uint64_t *count, uint64_t cap) {
    unsigned char *end = NULL;
    *begin = NULL;
    *count = 0;
    if (!sample_read(rdisp_vc(object, rsm_bank) + RDISP_VC_CHILDREN, begin, 8) ||
        !sample_read(rdisp_vc(object, rsm_bank) + RDISP_VC_CHILDREN + 8, &end, 8) || !*begin ||
        end < *begin || (end - *begin) % 8) {
        return 0;
    }
    *count = (uint64_t)(end - *begin) / 8;
    if (*count > cap) {
        *count = cap;
        ++rsm_capped;
    }
    return 1;
}
/* The pose block of a component as an xf (its pose in its cached parent). */
static int rsm_pose_of(unsigned char *object, rdisp_xf *out) {
    unsigned char *block = NULL;
    float f[16];
    if (!sample_read(rdisp_vc(object, rsm_bank) + RDISP_VC_BLOCK, &block, 8) || !block ||
        !sample_read(block, f, 64) || !rdisp_finite(f)) {
        return 0;
    }
    rdisp_xf_from(f, out);
    return 1;
}
/* Slot 10 entry of a step frame (MoveWorker; after rdisp_sample, before rshot_sample and every display
 * layer). */
static void rsm_sample(void) {
    if (!rsm_armed || !stats.active || InterlockedCompareExchange(&rf_frame_open, 0, 0)) {
        return;
    }
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    unsigned bank = 2;
    unsigned char *camera, *table, *entries, *anchor;
    uint64_t count = 0;
    if (!image || !sample_read(X4P(RDISP_VIEW_INDEX), &bank, 4) || bank > 1 ||
        !rdisp_table(bank, &camera, &table, &entries, &count, &anchor) ||
        !sample_read(entries, rsm_bytes, (size_t)count * RDISP_ENTRY)) {
        rsm_reset();
        ++rsm_sample_fail;
        return;
    }
    unsigned zi = 0;
    for (unsigned i = 1; i < count && !zi; i++) {
        unsigned char *key = rdisp_entry_key(rsm_bytes, i);
        if (key && rdisp_is_zone(key)) {
            zi = i;
        }
    }
    if (!zi) {
        rsm_reset();
        ++rsm_no_zone;
        return;
    }
    unsigned char *zone = rdisp_entry_key(rsm_bytes, zi), *sector = NULL;
    float f[16];
    rdisp_xf now, zxf;
    rsm_bank = bank;
    ++rsm_samples;
    rdisp_entry_pose(rsm_bytes, zi, f);
    if (!rdisp_finite(f) || !rsm_pose_of(zone, &zxf) || !sample_read(rdisp_vc(zone, bank), &sector, 8)) {
        rsm_reset();
        ++rsm_sample_fail;
        return;
    }
    rdisp_xf_from(f, &now);
    /* the camera's own step in its zone */
    const int same =
            rsm_cam.valid && rsm_cam.zone == zone && rsm_cam.camera == camera && rsm_tick + 1 == stats.issued;
    rsm_cam.moving = rsm_cam.turning = 0;
    if (same) {
        double w[3];
        rdisp_motion_of(&rsm_cam.sim, &now, rsm_cam.dp, w);
        rsm_cam.step_m = rdisp_norm3(rsm_cam.dp);
        rsm_cam.step_rad = rdisp_norm3(w);
        if (rsm_cam.step_m <= RDISP_SNAP_POSITION && rsm_cam.step_rad <= RDISP_SNAP_ANGLE) {
            rsm_cam.moving = rsm_cam.step_m > RSM_MOVE_M;
            rsm_cam.turning = rsm_cam.step_rad > RSM_MOVE_RAD;
        }
    } else {
        rsm_cam.drawn_valid = 0;
    }
    if (rsm_tick + 1 != stats.issued) {
        rsm_valid = 0; /* the previous sample is not the step before: no steps from it */
    }
    rsm_cam.sim = now;
    rsm_cam.camera = camera;
    rsm_cam.zone = zone;
    rsm_cam.zi = zi;
    rsm_cam.valid = 1;
    for (unsigned j = 0; j < 3; j++) {
        rsm_cam.sector[j] =
                now.t[0] * zxf.r[j] + now.t[1] * zxf.r[3 + j] + now.t[2] * zxf.r[6 + j] + zxf.t[j];
    }
    /* the objects */
    const unsigned next = rsm_gen ^ 1;
    unsigned n = 0;
    memset(rsm_hash[next], 0, sizeof(rsm_hash[next]));
    memset(rsm_tracked, 0, sizeof(rsm_tracked));
    unsigned char *begin = NULL;
    uint64_t kids = 0;
    /* the bullets of this step (before the zones: a bullet is in no children vector) */
    for (unsigned c = 0; c < rshot_note_count; c++) {
        unsigned char *object = rshot_notes[c], *parent = NULL;
        uint64_t id = 0;
        if (!sample_read(object + RDISP_ID, &id, 8) || rshot_live(id) != object ||
            rradar_vt(object) != RSHOT_VTABLE || !sample_read(rdisp_vc(object, bank), &parent, 8)) {
            continue;
        }
        rdisp_xf pxf;
        const rdisp_xf *xf = &zxf;
        if (parent != zone) { /* a bullet of another zone: of this sector, else out of the picture */
            unsigned char *above = NULL;
            if (!parent || !sector || !sample_read(rdisp_vc(parent, bank), &above, 8) || above != sector ||
                !rsm_pose_of(parent, &pxf)) {
                ++rsm_shots_out;
                continue;
            }
            xf = &pxf;
        }
        rsm_add(next, &n, object, NULL, RSM_SHOT, xf);
    }
    /* the sector's zones and their children */
    if (sector && rsm_children(sector, &begin, &kids, RSM_ZONES)) {
        for (uint64_t z = 0; z < kids; z++) {
            unsigned char *child = NULL, *parent = NULL;
            rdisp_xf cxf;
            if (!sample_read(begin + 8 * z, &child, 8) || !child ||
                !sample_read(rdisp_vc(child, bank), &parent, 8) || parent != sector) {
                continue;
            }
            if (child != zone && !rdisp_is_zone(child)) {
                rdisp_xf id;
                rdisp_identity(&id);
                rsm_add(next, &n, child, sector, RSM_FAR, &id);
                continue;
            }
            if (!rsm_pose_of(child, &cxf)) {
                continue;
            }
            ++rsm_zones_seen;
            if (child != zone) {
                double d2 = 0;
                for (unsigned j = 0; j < 3; j++) {
                    const double d = cxf.t[j] - rsm_cam.sector[j];
                    d2 += d * d;
                }
                if (d2 > RSM_FAR_ZONE_M * RSM_FAR_ZONE_M) {
                    ++rsm_zones_far;
                    continue;
                }
            }
            unsigned char *cb = NULL;
            uint64_t cn = 0;
            if (!rsm_children(child, &cb, &cn, RSM_ITEMS)) {
                continue;
            }
            for (uint64_t c = 0; c < cn; c++) {
                unsigned char *object = NULL;
                if (sample_read(cb + 8 * c, &object, 8)) {
                    rsm_add(next, &n, object, child, child == zone ? RSM_ZONE : RSM_FAR, &cxf);
                }
            }
        }
    }
    /* the camera's chain below the zone: the children of each member */
    for (unsigned i = 1; i < zi; i++) {
        unsigned char *key = rdisp_entry_key(rsm_bytes, i), *cb = NULL;
        uint64_t cn = 0;
        if (!key || !rsm_children(key, &cb, &cn, RSM_NEAR_PER)) {
            continue;
        }
        for (uint64_t c = 0; c < cn; c++) {
            unsigned char *object = NULL;
            if (sample_read(cb + 8 * c, &object, 8)) {
                rsm_add(next, &n, object, key, RSM_NEAR, NULL);
            }
        }
    }
    rsm_count[next] = n;
    rsm_gen = next;
    rsm_valid = 1;
    rsm_tick = stats.issued;
    if (n > rsm_objs_max) {
        rsm_objs_max = n;
    }
    QueryPerformanceCounter(&t1);
    rsm_sample_us = rf_us(t1.QuadPart - t0.QuadPart);
    rsm_sample_us_sum += rsm_sample_us;
    if (rsm_sample_us > rsm_sample_us_max) {
        rsm_sample_us_max = rsm_sample_us;
    }
}

/* ---- Each frame ---- */

static void rsm_note(rsm_cat *c, double share, double along, double a, int still, double m, double mrad) {
    ++c->n;
    if (still) {
        ++c->still;
    }
    if (along < -0.02) {
        ++c->back;
    }
    double b = share * 16.0;
    unsigned bin = !(b > 0) ? 0 : b >= (double)RSM_BINS ? RSM_BINS : (unsigned)b;
    ++c->hist[bin];
    c->err2 += (along - a) * (along - a);
    if (share > c->share_max) {
        c->share_max = share;
    }
    if (m > c->m_max) {
        c->m_max = m;
    }
    if (mrad > c->mrad_max) {
        c->mrad_max = mrad;
    }
}
/* Right before X4's slot 10 (MoveWorker; pres_render_call): what this call draws against what the previous
 * one drew. */
static void rsm_frame(void) {
    if (!rsm_armed || !stats.active || !rsm_valid) {
        return;
    }
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    const int extra = InterlockedCompareExchange(&rf_frame_open, 0, 0) != 0,
              mid = InterlockedCompareExchange(&rmid_open, 0, 0) != 0;
    const double d = (double)stats.issued + (rf_fps ? rdisp_s_time : 0.0);
    ++rsm_seq;
    ++rsm_frames[mid ? 2 : extra ? 1 : 0];
    ++rsm_frame_calls;
    int valid = rsm_have_last && (t0.QuadPart - rsm_last_qpc) * 1000 <= (int64_t)RSM_GAP_MS * rf_freq();
    const double a = valid ? d - rsm_last_d : 0.0;
    if (valid && (a < -0.5 || a > 4.0)) {
        valid = 0;
    }
    rsm_have_last = 1;
    rsm_last_d = d;
    rsm_last_qpc = t0.QuadPart;
    const int stall = valid && a < 0.02;
    if (valid) {
        ++rsm_measured;
        rsm_adv_sum += a;
        if (stall) {
            ++rsm_clock_stalls;
        }
    }
    unsigned bank = 2;
    if (!sample_read(X4P(RDISP_VIEW_INDEX), &bank, 4) || bank != rsm_bank) {
        ++rsm_bank_changed;
        rsm_have_last = 0;
        return;
    }
    const int count_it = valid && !stall;
    unsigned measured[RSM_CATS] = {0}, still_any[RSM_CATS] = {0};
    /* the camera in its zone */
    {
        unsigned char *camera, *table, *entries, *anchor, *key = NULL;
        uint64_t count = 0;
        float f[16];
        if (rsm_cam.valid && rdisp_table(bank, &camera, &table, &entries, &count, &anchor) &&
            camera == rsm_cam.camera && rsm_cam.zi < count &&
            sample_read(entries + rsm_cam.zi * RDISP_ENTRY, &key, 8) && key == rsm_cam.zone &&
            sample_read(entries + rsm_cam.zi * RDISP_ENTRY + RDISP_ENTRY_POSE, f, 64) && rdisp_finite(f)) {
            if (count_it && rsm_cam.drawn_valid && rsm_cam.drawn_seq + 1 == rsm_seq) {
                rdisp_xf p, q;
                rdisp_xf_from(rsm_cam.drawn, &p);
                rdisp_xf_from(f, &q);
                if (rsm_cam.moving) {
                    double dt[3] = {q.t[0] - p.t[0], q.t[1] - p.t[1], q.t[2] - p.t[2]};
                    const double m = rdisp_norm3(dt);
                    const double along =
                            (dt[0] * rsm_cam.dp[0] + dt[1] * rsm_cam.dp[1] + dt[2] * rsm_cam.dp[2]) /
                            (rsm_cam.step_m * rsm_cam.step_m);
                    const int still =
                            f[0] == rsm_cam.drawn[0] && f[1] == rsm_cam.drawn[1] && f[2] == rsm_cam.drawn[2];
                    rsm_note(&rsm_cats[RSM_CAMT], m / rsm_cam.step_m, along, a, still, m, 0);
                    ++measured[RSM_CAMT];
                    still_any[RSM_CAMT] |= (unsigned)still;
                }
                if (rsm_cam.turning) {
                    const double angle = predict_angle(q.r, p.r);
                    const int still = !memcmp(f + 4, rsm_cam.drawn + 4, 48);
                    rsm_note(&rsm_cats[RSM_CAMR], angle / rsm_cam.step_rad, angle / rsm_cam.step_rad, a,
                             still, 0, angle * 1000.0);
                    ++measured[RSM_CAMR];
                    still_any[RSM_CAMR] |= (unsigned)still;
                }
            }
            memcpy(rsm_cam.drawn, f, 64);
            rsm_cam.drawn_valid = 1;
            rsm_cam.drawn_seq = rsm_seq;
        } else {
            rsm_cam.drawn_valid = 0;
        }
    }
    /* the followed objects */
    rsm_obj *objs = rsm_objs[rsm_gen];
    const unsigned n = rsm_count[rsm_gen];
    for (unsigned i = 0; i < n; i++) {
        rsm_obj *o = &objs[i];
        if (!o->tracked) {
            continue;
        }
        unsigned char *block = NULL;
        float f[16];
        if (!sample_read(rdisp_vc(o->object, bank) + RDISP_VC_BLOCK, &block, 8) || !block ||
            !sample_read(block, f, 64) || !rdisp_finite(f)) {
            o->drawn_valid = 0;
            continue;
        }
        if (count_it && o->drawn_valid && o->drawn_seq + 1 == rsm_seq) {
            const int still = !memcmp(f, o->drawn, 64);
            rsm_cat *c = &rsm_cats[o->cat];
            if (o->moving) {
                double dt[3] = {(double)f[0] - (double)o->drawn[0], (double)f[1] - (double)o->drawn[1],
                                (double)f[2] - (double)o->drawn[2]};
                const double m = rdisp_norm3(dt);
                const double along =
                        (dt[0] * o->dp[0] + dt[1] * o->dp[1] + dt[2] * o->dp[2]) / (o->step_m * o->step_m);
                rsm_note(c, m / o->step_m, along, a, still, m, o->dist > 1.0 ? m / o->dist * 1000.0 : 0.0);
            } else {
                rdisp_xf p, q;
                rdisp_xf_from(o->drawn, &p);
                rdisp_xf_from(f, &q);
                const double angle = predict_angle(q.r, p.r);
                rsm_note(c, angle / o->step_rad, angle / o->step_rad, a, still, 0, 0);
            }
            ++measured[o->cat];
            still_any[o->cat] |= (unsigned)still;
        }
        memcpy(o->drawn, f, 64);
        o->drawn_valid = 1;
        o->drawn_seq = rsm_seq;
    }
    for (unsigned c = 0; c < RSM_CATS; c++) {
        if (measured[c]) {
            ++rsm_cats[c].frames;
            if (still_any[c]) {
                ++rsm_cats[c].still_frames;
            }
        }
    }
    QueryPerformanceCounter(&t1);
    rsm_frame_us = rf_us(t1.QuadPart - t0.QuadPart);
    rsm_frame_us_sum += rsm_frame_us;
    if (rsm_frame_us > rsm_frame_us_max) {
        rsm_frame_us_max = rsm_frame_us;
    }
}

/* ---- Arming and rows ---- */

/* gate.render_smooth(on): a measurement, armed at any time. */
static int rsm_arm(int on) {
    if (on != 0 && on != 1) {
        return 0;
    }
    if (on && !rsm_armed) {
        rsm_reset();
        memset(rsm_cats, 0, sizeof(rsm_cats));
    }
    rsm_armed = on;
    return 1;
}
/* Part 0: the frames, samples, objects, zones and times of the whole run. */
static void rsm_status_totals(status_row *row) {
    status_int(row, "armed", rsm_armed);
    status_int(row, "valid", rsm_valid);
    status_key(row, "frames");
    status_append_u64(row, rsm_frames[0]);
    status_append_text(row, "/");
    status_append_u64(row, rsm_frames[1]);
    status_append_text(row, "/");
    status_append_u64(row, rsm_frames[2]);
    status_u64(row, "measured", rsm_measured);
    status_u64(row, "clock_stalls", rsm_clock_stalls);
    status_fixed(row, "adv_sum_x1000", rsm_adv_sum * 1000.0, 0);
    status_u64(row, "samples", rsm_samples);
    status_u64(row, "sample_fail", rsm_sample_fail);
    status_u64(row, "no_zone", rsm_no_zone);
    status_uint(row, "objs", rsm_count[rsm_gen]);
    status_uint(row, "objs_max", rsm_objs_max);
    status_key(row, "tracked");
    status_append_uint(row, rsm_tracked[RSM_ZONE]);
    status_append_text(row, "/");
    status_append_uint(row, rsm_tracked[RSM_FAR]);
    status_append_text(row, "/");
    status_append_uint(row, rsm_tracked[RSM_NEAR]);
    status_append_text(row, "/");
    status_append_uint(row, rsm_tracked[RSM_SHOT]);
    status_u64(row, "capped", rsm_capped);
    status_u64(row, "reparented", rsm_reparented);
    status_u64(row, "bank_changed", rsm_bank_changed);
    status_key(row, "zones");
    status_append_u64(row, rsm_zones_seen);
    status_append_text(row, "/");
    status_append_u64(row, rsm_zones_far);
    status_key(row, "sample_us");
    status_append_u64(row, rsm_sample_us);
    status_append_text(row, "/");
    status_append_u64(row, rsm_samples ? rsm_sample_us_sum / rsm_samples : 0);
    status_append_text(row, "/");
    status_append_u64(row, rsm_sample_us_max);
    status_key(row, "frame_us");
    status_append_u64(row, rsm_frame_us);
    status_append_text(row, "/");
    status_append_u64(row, rsm_frame_calls ? rsm_frame_us_sum / rsm_frame_calls : 0);
    status_append_text(row, "/");
    status_append_u64(row, rsm_frame_us_max);
    status_u64(row, "shots_out", rsm_shots_out);
}
/* Part 0: the counters since the arm. Part 1..RSM_CATS: one category's counters since the arm, its maxima
 * since the previous call of that part, and its share histogram. */
static int rsm_status(char *out, size_t capacity, unsigned part) {
    if (part > RSM_CATS) {
        return 0;
    }
    status_row row = status_begin(out, capacity);
    if (!part) {
        rsm_status_totals(&row);
        return status_end(&row);
    }
    rsm_cat *k = &rsm_cats[part - 1];
    status_text(&row, "cat", rsm_names[part - 1]);
    status_key(&row, "n");
    status_append_u64(&row, k->frames);
    status_append_text(&row, "/");
    status_append_u64(&row, k->still_frames);
    status_append_text(&row, "/");
    status_append_u64(&row, k->n);
    status_append_text(&row, "/");
    status_append_u64(&row, k->still);
    status_append_text(&row, "/");
    status_append_u64(&row, k->back);
    status_append_text(&row, "/");
    status_append_fixed(&row, k->err2 * 1e6, 0);
    status_append_text(&row, "/");
    status_append_fixed(&row, k->share_max * 1000.0, 0);
    status_append_text(&row, "/");
    status_append_fixed(&row, k->m_max * 1000.0, 0);
    status_append_text(&row, "/");
    status_append_fixed(&row, k->mrad_max * 1000.0, 0);
    status_key(&row, "hist");
    if (!status_fits(&row)) {
        return 0;
    }
    for (unsigned b = 0; b <= RSM_BINS; b++) {
        if (b) {
            status_append_text(&row, ",");
        }
        status_append_u64(&row, k->hist[b]);
        if (!status_fits(&row)) {
            return 0;
        }
    }
    k->share_max = k->m_max = k->mrad_max = 0;
    return status_length(&row);
}
