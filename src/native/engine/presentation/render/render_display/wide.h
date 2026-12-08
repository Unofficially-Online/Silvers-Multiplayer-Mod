/* Render display, part: stage 3 beyond the camera's zone and below it (native_gate_render_wide),
 * the step's sample of the moving objects, and the RENDER_WIDE row. */

/* ---- Stage 3 beyond the camera's zone (native_gate_render_wide, on with stage 3) ---- */

/* The children of the sector's other zones within RDISP_FAR_M of the camera join the items with their own
 * zone as parent; farther, a step's motion is under a pixel. The camera zone's children come first. The zones
 * in reach are kept for the bullets (render_shots.h). */
/* OFF unless asked (native_gate_render_wide = true) since 5 Dec: on the rc3 base, rooms --apart with this
 * stage on and the frame cap at 240 had the runtime-ID word of the two clients apart in five short bursts
 * (ticks 12,289 to 12,461, both runs of that configuration; two people of the room player 1 stood in spoke
 * their lines in the opposite order), clean with the stage off and with the cap at 60. The cause was not this
 * stage (6 Dec: presentation/render/character_play.h, "What a body draws for its looks"; docs/PIPELINING.md);
 * off until its gain is measured again. */
static int rdisp_wide_on = 0;
static struct {
    unsigned char *zone;
    rdisp_xf xf;
} rdisp_far_list[RDISP_FAR_ZONES]; /* rdisp_far_count, rdisp_far_items: sample.h, with the reset */
static double rdisp_far_eye[3]; /* the camera in the sector at the step */
static uint64_t rdisp_far_samples, rdisp_far_zones_max, rdisp_far_items_max, rdisp_far_walked,
        rdisp_far_capped, rdisp_far_beyond, rdisp_far_no_sector, rdisp_far_shots;
static int rdisp_wide_arm(int on, int started) {
    if (on != 0 && on != 1) {
        return 0;
    }
    if (started) {
        return rdisp_wide_on == on;
    }
    rdisp_wide_on = on;
    return 1;
}
/* A place in a zone's frame, in the sector: within `reach` of the camera? */
static int rdisp_far_within(const rdisp_xf *zone, const float pose[16], double reach) {
    double d2 = 0;
    for (unsigned j = 0; j < 3; j++) {
        const double at = (double)pose[0] * zone->r[j] + (double)pose[1] * zone->r[3 + j] +
                          (double)pose[2] * zone->r[6 + j] + zone->t[j] - rdisp_far_eye[j];
        d2 += at * at;
    }
    return d2 <= reach * reach;
}
/* The zone's pose in the sector when it is one of the step's zones in reach (not the camera's own), else
 * NULL. */
static const rdisp_xf *rdisp_far_zone(const unsigned char *zone) {
    for (unsigned i = 0; i < rdisp_far_count; i++) {
        if (rdisp_far_list[i].zone == zone) {
            return &rdisp_far_list[i].xf;
        }
    }
    return NULL;
}
/* One child of `parent` into the step's sample (far: its zone's pose in the sector, NULL for the camera's
 * zone). */
static int rdisp_sample_child(unsigned next, unsigned *count, unsigned char *object, unsigned char *parent,
                              unsigned bank, const rdisp_xf *zxf) {
    rdisp_item *it = &rdisp_items[next][*count];
    unsigned char *vc;
    if (!object || *count >= RDISP_ITEMS) {
        return 0;
    }
    vc = rdisp_vc(object, bank);
    if (!sample_read(vc, &it->parent, 8) || it->parent != parent ||
        !sample_read(vc + RDISP_VC_BLOCK, &it->block, 8) || !it->block || ((uintptr_t)it->block & 15) ||
        !sample_read(it->block, it->pose, 64) || !rdisp_finite(it->pose) ||
        !sample_read(object + RDISP_ID, &it->id, 8)) {
        return 0;
    }
    if (zxf && !rdisp_far_within(zxf, it->pose, RDISP_FAR_M)) {
        ++rdisp_far_beyond;
        return 0;
    }
    it->object = object;
    it->motion = it->moved = it->snap = it->other = 0;
    it->fresh = 1;
    it->ahead = 0;
    /* The previous step's pose of the same object (same ID, same parent): the motion N-1 -> N. */
    int k = rdisp_items_valid ? rdisp_lookup(rdisp_gen, object) : -1;
    if (k >= 0) {
        const rdisp_item *p = &rdisp_items[rdisp_gen][k];
        int changed = memcmp(p->pose, it->pose, 64) != 0;
        if (p->id == it->id) {
            it->other = p->other;
            it->ahead = p->ahead;
            it->fresh = 0;
        }
        if (p->id != it->id || p->parent != it->parent) {
            ++rdisp_reparented;
        } else if (changed || (p->motion && !p->snap)) {
            rdisp_xf a, b;
            rdisp_xf_from(p->pose, &a);
            rdisp_xf_from(it->pose, &b);
            /* What extrapolating the previous motion one step would have drawn, against this step. */
            if (p->motion && !p->snap) {
                rdisp_error(&a, p->dp, p->w, &b, &rdisp_err_m, &rdisp_err_rad);
            }
            if (changed) {
                rdisp_motion_of(&a, &b, it->dp, it->w);
                it->motion = 1;
                if (rdisp_norm3(it->dp) > RDISP_SNAP_POSITION || rdisp_norm3(it->w) > RDISP_SNAP_ANGLE) {
                    it->snap = 1;
                    ++rdisp_snaps;
                } else {
                    it->moved = 1;
                }
            }
        }
    }
    rdisp_insert(next, *count);
    ++*count;
    return 1;
}
static int rdisp_children_of(unsigned char *object, unsigned bank, unsigned char **begin, uint64_t *count) {
    unsigned char *end = NULL;
    *begin = NULL;
    *count = 0;
    if (!sample_read(rdisp_vc(object, bank) + RDISP_VC_CHILDREN, begin, 8) ||
        !sample_read(rdisp_vc(object, bank) + RDISP_VC_CHILDREN + 8, &end, 8) || end < *begin ||
        (end - *begin) % 8) {
        return 0;
    }
    *count = *begin ? (uint64_t)(end - *begin) / 8 : 0;
    return 1;
}
/* The sector's other zones near the camera (zi: the view bank's entry of the camera's zone). */
static void rdisp_sample_far(unsigned bank, unsigned next, unsigned *count, unsigned zi) {
    unsigned char *zvc = rdisp_vc(rdisp_zone, bank), *sector = NULL, *block = NULL, *begin = NULL;
    float f[16];
    rdisp_xf zxf, cam;
    uint64_t zones = 0;
    if (!sample_read(zvc, &sector, 8) || !sector || !sample_read(zvc + RDISP_VC_BLOCK, &block, 8) || !block ||
        !sample_read(block, f, 64) || !rdisp_finite(f) || !rdisp_children_of(sector, bank, &begin, &zones)) {
        ++rdisp_far_no_sector;
        return;
    }
    rdisp_xf_from(f, &zxf);
    rdisp_entry_pose(rdisp_cam.bytes, zi, f);
    rdisp_xf_from(f, &cam);
    for (unsigned j = 0; j < 3; j++) {
        rdisp_far_eye[j] = cam.t[0] * zxf.r[j] + cam.t[1] * zxf.r[3 + j] + cam.t[2] * zxf.r[6 + j] + zxf.t[j];
    }
    ++rdisp_far_samples;
    if (zones > RDISP_FAR_WALK) {
        zones = RDISP_FAR_WALK;
        ++rdisp_far_capped;
    }
    for (uint64_t z = 0; z < zones; z++) {
        unsigned char *zone = NULL, *parent = NULL, *kids = NULL;
        uint64_t n = 0;
        if (!sample_read(begin + 8 * z, &zone, 8) || !zone || zone == rdisp_zone) {
            continue;
        }
        unsigned char *vc = rdisp_vc(zone, bank);
        if (!sample_read(vc, &parent, 8) || parent != sector ||
            !sample_read(vc + RDISP_VC_BLOCK, &block, 8) || !block || !sample_read(block, f, 64) ||
            !rdisp_finite(f)) {
            continue;
        }
        double d2 = 0;
        for (unsigned j = 0; j < 3; j++) {
            const double d = (double)f[j] - rdisp_far_eye[j];
            d2 += d * d;
        }
        if (d2 > RDISP_FAR_ZONE_M * RDISP_FAR_ZONE_M || !rdisp_is_zone(zone)) {
            continue;
        }
        ++rdisp_far_walked;
        if (rdisp_far_count >= RDISP_FAR_ZONES) {
            ++rdisp_far_capped;
            break;
        }
        rdisp_far_list[rdisp_far_count].zone = zone;
        rdisp_xf_from(f, &rdisp_far_list[rdisp_far_count].xf);
        const rdisp_xf *xf = &rdisp_far_list[rdisp_far_count++].xf;
        if (!rdisp_children_of(zone, bank, &kids, &n)) {
            continue;
        }
        for (uint64_t c = 0; c < n; c++) {
            unsigned char *object = NULL;
            if (*count >= RDISP_ITEMS) {
                ++rdisp_far_capped;
                break;
            }
            if (sample_read(kids + 8 * c, &object, 8)) {
                rdisp_sample_child(next, count, object, zone, bank, xf);
            }
        }
    }
    if (rdisp_far_count > rdisp_far_zones_max) {
        rdisp_far_zones_max = rdisp_far_count;
    }
}

/* ---- Stage 3 below the camera's zone: the children of the camera's own chain (the same switch) ---- */

/* The people of the room a player walks in and the ship's own moving parts: each member of the camera's chain
 * below the zone adds its children that are no chain member, at most RDISP_NEAR_PER a member. A component
 * another layer draws itself is left to it (rdisp_claimed). */
static unsigned rdisp_near_items;
static uint64_t rdisp_near_items_max, rdisp_near_capped;
static void rdisp_sample_near(unsigned bank, unsigned next, unsigned *count, unsigned zi) {
    for (unsigned i = 1; i < zi; i++) {
        unsigned char *member = rdisp_entry_key(rdisp_cam.bytes, i), *kids = NULL;
        uint64_t n = 0;
        if (!member || !rdisp_children_of(member, bank, &kids, &n)) {
            continue;
        }
        if (n > RDISP_NEAR_PER) {
            n = RDISP_NEAR_PER;
            ++rdisp_near_capped;
        }
        for (uint64_t c = 0; c < n; c++) {
            unsigned char *object = NULL;
            int chain = 0;
            if (*count >= RDISP_ITEMS) {
                ++rdisp_near_capped;
                return;
            }
            if (!sample_read(kids + 8 * c, &object, 8) || !object) {
                continue;
            }
            for (unsigned j = 1; j < rdisp_cam.count && !chain; j++) {
                chain = rdisp_entry_key(rdisp_cam.bytes, j) == object;
            }
            if (!chain) {
                rdisp_sample_child(next, count, object, member, bank, NULL);
            }
        }
    }
}
static int rdisp_sample_items(unsigned bank) {
    unsigned next = rdisp_gen ^ 1, n = 0, zi = 0;
    memset(rdisp_hash[next], 0, sizeof(rdisp_hash[next]));
    rdisp_item_count[next] = 0;
    rdisp_zone = NULL;
    rdisp_far_count = 0;
    rdisp_far_items = 0;
    for (unsigned i = 1; rdisp_cam.valid && i < rdisp_cam.count && !rdisp_zone; i++) {
        unsigned char *key = rdisp_entry_key(rdisp_cam.bytes, i);
        if (key && rdisp_is_zone(key)) {
            rdisp_zone = key;
            zi = i;
        }
    }
    unsigned char *begin = NULL, *end = NULL;
    if (!rdisp_zone || !sample_read(rdisp_vc(rdisp_zone, bank) + RDISP_VC_CHILDREN, &begin, 8) ||
        !sample_read(rdisp_vc(rdisp_zone, bank) + RDISP_VC_CHILDREN + 8, &end, 8) || end < begin ||
        (end - begin) % 8) {
        ++rdisp_zone_missing;
        rdisp_items_valid = 0;
        rdisp_gen = next;
        return 0;
    }
    uint64_t children = (uint64_t)(end - begin) / 8;
    rdisp_items_partial = children > RDISP_ITEMS;
    if (children > RDISP_ITEMS) {
        ++rdisp_capped;
        children = RDISP_ITEMS;
    }
    for (uint64_t c = 0; c < children; c++) {
        unsigned char *object = NULL;
        if (sample_read(begin + 8 * c, &object, 8)) {
            rdisp_sample_child(next, &n, object, rdisp_zone, bank, NULL);
        }
    }
    rdisp_near_items = 0;
    if (rdisp_wide_on) {
        const unsigned zone_n = n;
        rdisp_sample_near(bank, next, &n, zi);
        rdisp_near_items = n - zone_n;
        if (rdisp_near_items > rdisp_near_items_max) {
            rdisp_near_items_max = rdisp_near_items;
        }
        const unsigned own = n;
        rdisp_sample_far(bank, next, &n, zi);
        rdisp_far_items = n - own;
        if (rdisp_far_items > rdisp_far_items_max) {
            rdisp_far_items_max = rdisp_far_items;
        }
    }
    rdisp_item_count[next] = n;
    rdisp_gen = next;
    rdisp_items_valid = 1;
    if (n > rdisp_items_max) {
        rdisp_items_max = n;
    }
    return 1;
}
/* gate.render_wide_status(): the step's other zones and their items. */
static int rdisp_wide_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "on", rdisp_wide_on);
    status_uint(&row, "zones", rdisp_far_count);
    status_u64(&row, "zones_max", rdisp_far_zones_max);
    status_uint(&row, "items", rdisp_far_items);
    status_u64(&row, "items_max", rdisp_far_items_max);
    status_u64(&row, "samples", rdisp_far_samples);
    status_u64(&row, "walked", rdisp_far_walked);
    status_u64(&row, "beyond", rdisp_far_beyond);
    status_u64(&row, "capped", rdisp_far_capped);
    status_u64(&row, "no_sector", rdisp_far_no_sector);
    status_u64(&row, "shots", rdisp_far_shots);
    status_fixed(&row, "reach_m", RDISP_FAR_M, 0);
    status_uint(&row, "near", rdisp_near_items);
    status_u64(&row, "near_max", rdisp_near_items_max);
    status_u64(&row, "near_capped", rdisp_near_capped);
    status_u64(&row, "claimed", rdisp_claimed_n);
    return status_end(&row);
}
