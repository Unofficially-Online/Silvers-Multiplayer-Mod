/* Render foot, part: reading the engine with guarded reads: figures, their animations, the players'
 * places and rooms, the own landing. */

/* ---- Reading the engine (guarded reads only) ---- */

static int rfoot_is_npc(unsigned char *object) {
    void *vt = NULL;
    return sample_read(object, &vt, 8) && vt == (void *)(X4P(RFOOT_NPC_VTABLE));
}
/* An asset handle's object (GetAssetIntern's table walk); NULL when there is none. */
static unsigned char *rfoot_asset(uint64_t handle) {
    const unsigned type = (unsigned)((handle >> 32) & 0xffu);
    const uint64_t index = handle & 0xffffffu;
    unsigned char *manager = NULL, *table = NULL, *object = NULL;
    uint64_t count = 0;
    if (type < 1u || type > 15u || !sample_read(X4P(RFOOT_ASSETS), &manager, 8) || !manager ||
        !sample_read(X4P(RFOOT_ASSET_COUNTS) + 8u * type, &count, 8) || index >= count ||
        !sample_read(manager + (RFOOT_ASSET_TABLES + (uint64_t)type) * 0x18u, &table, 8) || !table ||
        !sample_read(table + index * RFOOT_ASSET_ENTRY, &object, 8)) {
        return NULL;
    }
    return object;
}
/* The body's character handle: the state's map under key 1 (BodyClass::Move's lower bound), else the default.
 */
static int rfoot_character(unsigned char *state, uint64_t *handle) {
    unsigned char *header = state + RFOOT_STATE_MAP, *node = NULL, *found = header;
    int32_t key = 0;
    if (!sample_read(header + 8, &node, 8)) {
        return 0;
    }
    for (unsigned depth = 0; node && depth < 64; depth++) {
        if (!sample_read(node + 0x20, &key, 4)) {
            return 0;
        }
        if (key >= 1) {
            found = node;
            if (!sample_read(node + 8, &node, 8)) {
                return 0;
            }
        } else if (!sample_read(node + 0x10, &node, 8)) {
            return 0;
        }
    }
    if (found != header && sample_read(found + 0x20, &key, 4) && key <= 1) {
        return sample_read(found + 0x68, handle, 8);
    }
    return sample_read(X4P(RFOOT_DEFAULT_HANDLE), handle, 8);
}
/* The figure's animation controls (motion data's low 16 bits, elapsed), the current motion's index or 0xff.
 */
static void rfoot_anims(unsigned char *npc, rfoot_person_row *r) {
    unsigned char *body = npc + RFOOT_NPC_BODY, *state = NULL, *instance = NULL, *holder = NULL, *list = NULL,
                  *array = NULL, *motion = NULL, *current = NULL;
    uint64_t character = 0, motion_handle = 0;
    uint32_t count = 0;
    r->anims = 0;
    r->current = 0xff;
    ++rfoot_anim_reads;
    if (!sample_read(body + RFOOT_BODY_STATE, &state, 8) || !state || !rfoot_character(state, &character) ||
        ((character >> 32) & 0xffu) == 0xffu || !(instance = rfoot_asset(character)) ||
        !sample_read(instance + RFOOT_INSTANCE_CONTROLS, &holder, 8) || !holder ||
        !sample_read(holder + RFOOT_CONTROLS, &list, 8) || !list || !sample_read(list + 8, &array, 8) ||
        !sample_read(list + 0x10, &count, 4) || (count && !array)) {
        ++rfoot_anim_fail;
        return;
    }
    if (sample_read(state + RFOOT_STATE_MOTION, &motion_handle, 8) && (motion = rfoot_asset(motion_handle))) {
        (void)sample_read(motion + RFOOT_MOTION_DATA, &current, 8);
    }
    for (uint32_t i = 0; i < count && r->anims < RFOOT_ANIMS; i++) {
        unsigned char *control = NULL, *data = NULL;
        float elapsed = 0;
        if (!sample_read(array + 8u * i, &control, 8) || !control ||
            !sample_read(control + RFOOT_CONTROL_MOTION, &data, 8) ||
            !sample_read(control + RFOOT_CONTROL_ELAPSED, &elapsed, 4)) {
            continue;
        }
        if (data && data == current) {
            r->current = r->anims;
        }
        r->motion[r->anims] = (uint16_t)((uintptr_t)data >> 4);
        r->elapsed[r->anims] = elapsed;
        ++r->anims;
    }
}
/* A slot's walking player's FirstPersonController (slot 1: X4's player's movement controller), NULL when it
 * has none. */
static unsigned char *rfoot_player_fpc(unsigned slot) {
    unsigned char *fpc = NULL;
    void *vt = NULL;
    if (slot != 1) {
        return pfslot_walking_fpc(slot);
    }
    return pslot_p1 && sample_read(pslot_p1 + RFOOT_MOVEMENT, &fpc, 8) && fpc && sample_read(fpc, &vt, 8) &&
                           vt == (void *)(X4P(RFOOT_FPC_VTABLE))
                   ? fpc
                   : NULL;
}
/* A slot's player's own place in its room: its FirstPersonController's pose. */
static int rfoot_player_place(unsigned slot, float pose[16]) {
    unsigned char *fpc = rfoot_player_fpc(slot);
    return fpc && sample_read(fpc + RFOOT_FPC_POSE, pose, 64) && rdisp_finite(pose);
}
/* Whether that player stands: 1 on the ground, 0 in the air (X4's FPC, +0x220), -1 unknown; *speed its
 * vertical speed. */
static int rfoot_player_ground(unsigned slot, float *speed) {
    unsigned char *fpc = rfoot_player_fpc(slot), ground = 2;
    float v = 0;
    if (!fpc || !sample_read(fpc + RFOOT_FPC_GROUND, &ground, 1) || ground > 1 ||
        !sample_read(fpc + RFOOT_FPC_VSPEED, &v, 4) || !isfinite(v)) {
        return -1;
    }
    *speed = v;
    return ground;
}
/* The room a slot's player walks in (slot 1: X4's player's parent; slot k: where its upward pointer is). */
static unsigned char *rfoot_player_room(unsigned slot) {
    unsigned char *room = NULL;
    if (slot == 1) {
        return pslot_p1 && sample_read(pslot_p1 + RSHOT_PARENT, &room, 8) ? room : NULL;
    }
    return slot <= PILOT_SLOTS ? pslot_at(&pslots[slot]) : NULL;
}
static double rfoot_wrap(double a) {
    const double pi = 3.14159265358979323846;
    while (a > pi) {
        a -= 2.0 * pi;
    }
    while (a < -pi) {
        a += 2.0 * pi;
    }
    return a;
}
/* The object's drawn place in the zone: the published blocks composed up its cached parents to the zone. */
static int rfoot_in_zone(unsigned char *object, unsigned bank, unsigned char *zone, rdisp_xf *out) {
    rdisp_xf m, p;
    rdisp_identity(&m);
    unsigned char *at = object;
    for (unsigned depth = 0; at && at != zone && depth < RFOOT_CHAIN; depth++) {
        unsigned char *vc = rdisp_vc(at, bank), *block = NULL, *parent = NULL;
        float f[16];
        if (!sample_read(vc, &parent, 8) || !sample_read(vc + RDISP_VC_BLOCK, &block, 8)) {
            return 0;
        }
        if (block) {
            if (!sample_read(block, f, 64) || !rdisp_finite(f)) {
                return 0;
            }
            rdisp_xf_from(f, &p);
            rdisp_compose(&m, &p, &m);
        }
        at = parent;
    }
    if (at != zone) {
        return 0;
    }
    *out = m;
    return 1;
}
static float rfoot_yaw(const float pose[16]) {
    return (float)atan2((double)pose[12], (double)pose[14]);
} /* the forward row (z) in x/z */
/* A pose in room `from` as a pose in room `to`, both composed to this frame's zone from their published
 * blocks: a figure may stand in another room than its player. 1 converted. */
static int rfoot_across(unsigned char *from, unsigned char *to, unsigned bank, const float pose[16],
                        float out[16]) {
    rdisp_xf a, b, binv, p, q;
    if (!from || !to || !rdisp_zone || !rfoot_in_zone(from, bank, rdisp_zone, &a) ||
        !rfoot_in_zone(to, bank, rdisp_zone, &b) || !rdisp_inverse(&b, &binv)) {
        return 0;
    }
    rdisp_xf_from(pose, &p);
    rdisp_compose(&p, &a, &q);
    rdisp_compose(&q, &binv, &p);
    memcpy(out, pose, 64);
    rdisp_xf_to(&p, out);
    return rdisp_finite(out);
}
/* This client's own player landed at this step: its FPC in the air at the walking camera's sample of the step
 * before, on the ground now (render_display.h). Called once per walking step sample; it only reads. */
static int rfoot_own_landing(void) {
    float speed = 0;
    const int ground = rfoot_armed ? rfoot_player_ground(rfoot_own(), &speed) : -1;
    const int landed = ground == 1 && rfoot_own_ground == 0 && rfoot_own_ground_tick + 1 == stats.issued;
    rfoot_own_ground = ground;
    rfoot_own_ground_tick = stats.issued;
    if (landed) {
        ++rfoot_landings;
    }
    return landed;
}
/* This client's own player in the air (1), on the ground (0) or unknown (-1), as rfoot_own_landing read it at
 * this step (players/on_foot/foot_predict.h: a jump's or a fall's vertical is not walked along the floor). */
static int rfoot_own_air(void) {
    return rfoot_own_ground == 0 ? 1 : rfoot_own_ground == 1 ? 0 : -1;
}
