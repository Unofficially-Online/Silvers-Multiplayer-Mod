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
