/* Registry raw: a reserved ship's stored pathing state, read twice and returned as bytes for a row.
 * The construction fixture compares a new ship's motion between clients before any enrollment touches it.
 * Use it through gate.ship_raw_motion(handle, runtime ID) on the UI thread, for one reserved dynamic ship.
 * Turn on: native_gate_construction_test (D.EXCLUDED, the two-player fixture); off by default.
 * Limits: frame-relative pathing fields, never a sector pose; two equal reads are no atomic snapshot.
 * History: docs/native/history/registry_raw.md */

/* How it works.
 * Plain reads only: no navigation or transform getter, no enrollment or preparation call. The identity and
 * the two pathing state selectors are checked, both state records read, then all of it checked again; the
 * two captures must be byte-equal within one tick. */

/* Entry points (lua_ship_raw_motion is in lua/registry_fixture_lua.h).
 *   registry_raw_motion(...)  lua_ship_raw_motion (gate.ship_raw_motion), UI thread: the
 *                             SHIP_RAW_MOTION_1 row and its SHIP_RAW_MOTION_LOCAL_1 detail
 * Switch: native_gate_construction_test (excluded from sessions: the two-player fixture). */

/* ---- Capture record ---- */

/* X4 pointers are kept only to compare the two captures; the bytes go into the row. */
typedef struct {
    void *object, *type, *macro, *faction, *controller, *slots, *agent, *parent;
    uint64_t runtime, parent_runtime, refs[2][2];
    unsigned read, write;
    unsigned char vectors[2][72], mode[2][4], layer[2], attention[4], controller_time[21], bank_time[2][10];
} registry_raw_capture;
/* read_local, or a test's reader that changes bytes between the reads. */
typedef int (*registry_raw_reader)(const void *, void *, size_t);

/* ---- Identity ---- */

/* Find's object is the reserved ship, its controller and agent are its own, and no other slot holds it. */
static int registry_raw_identity(unsigned actor, uint64_t runtime, const dynamic_ship *reservation,
                                 snapshot_find_fn find, void *map, registry_raw_reader reader,
                                 registry_raw_capture *c, const char **why) {
    unsigned char *o = find(map, runtime, 4);
    void *owner, *type;
    uint64_t actual;
    *why = "identity";
    if (!o || !reader(o + 8, &actual, 8) || actual != runtime || world_identity_lookup(runtime) ||
        !registry_macro_detail(o, reservation->macro, why) ||
        !registry_owner_detail(o, reservation->owner, why) || !reader(o, &c->type, 8) ||
        !reader(o + X4_OFF_COMPONENT_MACRO, &c->macro, 8) ||
        !reader(o + X4_OFF_OBJECT_TRUE_OWNER, &c->faction, 8) ||
        !reader(o + X4_OFF_POSITIONAL_MOVEMENT_CONTROLLER, &c->controller, 8) || !c->controller ||
        !reader(c->controller, &type, 8) || type != X4P(X4_RVA_NAVIGATION_CONTROLLER_VTABLE) ||
        !reader((unsigned char *)c->controller + X4_OFF_NAVIGATION_CONTROLLER_OWNER, &owner, 8) ||
        owner != o ||
        !reader((unsigned char *)c->controller + X4_OFF_NAVIGATION_CONTROLLER_STATE_SLOTS, &c->slots, 8) ||
        (uintptr_t)c->slots < 0xad0 ||
        !reader((unsigned char *)c->controller + X4_OFF_NAVIGATION_CONTROLLER_AGENT, &c->agent, 8) ||
        c->agent != (unsigned char *)c->slots - 0xad0 ||
        !reader((unsigned char *)c->agent + X4_OFF_PATHING_AGENT_OWNER, &owner, 8) || owner != o) {
        return 0;
    }
    if (reservation->bound_tick && (actor_components[actor - 1] != o || actor_ids[actor - 1] != runtime)) {
        return 0;
    }
    if (!reservation->bound_tick && (actor_components[actor - 1] || actor_ids[actor - 1])) {
        return 0;
    }
    for (unsigned i = 0; i < ACTOR_CAPACITY; i++) {
        if (i != actor - 1 && (actor_components[i] == o || actor_ids[i] == runtime)) {
            return 0;
        }
    }
    c->object = o;
    c->runtime = runtime;
    return 1;
}

/* ---- One capture ---- */

static int registry_raw_once(unsigned actor, uint64_t runtime, const dynamic_ship *reservation,
                             snapshot_find_fn find, void *map, registry_raw_reader reader,
                             registry_raw_capture *c, const char **why) {
    memset(c, 0, sizeof(*c));
    if (!registry_raw_identity(actor, runtime, reservation, find, map, reader, c, why)) {
        return 0;
    }
    *why = "selectors";
    if (!reader(X4P(0x38f4ee4), &c->read, 4) || !reader(X4P(0x2f4b6f4), &c->write, 4) || c->read > 1 ||
        c->write > 1 || c->read + c->write != 1) {
        return 0;
    }
    *why = "fields";
    if (!reader((unsigned char *)c->object + X4_OFF_COMPONENT_PARENT, &c->parent, 8) ||
        (c->parent && !reader((unsigned char *)c->parent + 8, &c->parent_runtime, 8)) ||
        !reader((unsigned char *)c->object + X4_OFF_COMPONENT_ATTENTION, c->attention, 4) ||
        !reader((unsigned char *)c->controller + 0xc0, c->controller_time, 12) ||
        !reader((unsigned char *)c->controller + 0xd0, c->controller_time + 12, 9)) {
        return 0;
    }
    if (c->parent && !c->parent_runtime) {
        return 0;
    }
    for (unsigned i = 0; i < 2; i++) {
        unsigned char *b = (unsigned char *)c->slots + (i ? c->write : c->read) * 0x1a0;
        /* Six xyz vectors as the world schema has them, without the SIMD fourth lanes. */
        for (unsigned v = 0; v < 6; v++) {
            if (!reader(b + v * 16, c->vectors[i] + v * 12, 12)) {
                return 0;
            }
        }
        if (!reader(b + 0xb0, c->refs[i], 16) || !reader(b + 0xcc, c->mode[i], 4) ||
            !reader(b + 0x15b, c->layer + i, 1) || !reader(b + 0x150, c->bank_time[i], 8) ||
            !reader(b + 0x159, c->bank_time[i] + 8, 2)) {
            return 0;
        }
    }
    unsigned read, write;
    registry_raw_capture identity = {0};
    *why = "identity_recheck";
    if (!registry_raw_identity(actor, runtime, reservation, find, map, reader, &identity, why) ||
        identity.object != c->object || identity.type != c->type || identity.macro != c->macro ||
        identity.faction != c->faction || identity.controller != c->controller ||
        identity.slots != c->slots || identity.agent != c->agent) {
        return 0;
    }
    *why = "selectors_recheck";
    return reader(X4P(0x38f4ee4), &read, 4) && reader(X4P(0x2f4b6f4), &write, 4) && read == c->read &&
           write == c->write;
}

/* ---- Row ---- */

static void registry_raw_hex(char *out, const void *bytes, unsigned count) {
    static const char digits[] = "0123456789abcdef";
    const unsigned char *p = bytes;
    for (unsigned i = 0; i < count; i++) {
        out[i * 2] = digits[p[i] >> 4];
        out[i * 2 + 1] = digits[p[i] & 15];
    }
    out[count * 2] = 0;
}
static int registry_raw_motion(unsigned actor, uint64_t runtime, snapshot_find_fn find, void *map,
                               registry_raw_reader reader, char *out, size_t capacity, char *detail,
                               size_t detail_capacity, const char **why) {
    dynamic_ship reservation;
    uint64_t tick = stats.issued;
    *why = "arguments";
    if (actor_role(actor) != ACTOR_DYNAMIC_SHIP || !runtime || !find || !map || !reader) {
        return 0;
    }
    AcquireSRWLockShared(&registry_lock);
    reservation = dynamic_ships[actor - ACTOR_DYNAMIC_FIRST];
    ReleaseSRWLockShared(&registry_lock);
    registry_raw_capture first, second;
    if (!registry_raw_once(actor, runtime, &reservation, find, map, reader, &first, why) ||
        !registry_raw_once(actor, runtime, &reservation, find, map, reader, &second, why)) {
        return 0;
    }
    *why = "unstable";
    if (memcmp(&first, &second, sizeof(first)) || stats.issued != tick) {
        return 0;
    }
    AcquireSRWLockShared(&registry_lock);
    int unchanged = !memcmp(&reservation, &dynamic_ships[actor - ACTOR_DYNAMIC_FIRST], sizeof(reservation));
    ReleaseSRWLockShared(&registry_lock);
    if (!unchanged) {
        return 0;
    }
    uint64_t raw[5] = {first.parent_runtime, first.refs[0][0], first.refs[0][1], first.refs[1][0],
                       first.refs[1][1]},
             saved[5];
    unsigned flags = 0, unknown = 0;
    for (unsigned i = 0; i < 5; i++) {
        saved[i] = world_identity_lookup(raw[i]);
        if (raw[i] && !saved[i]) {
            flags |= 1u << i;
            ++unknown;
        }
    }
    /* The world nav rows' motion and timing bodies byte for byte, plus a raw pose subset; never a UI pose. */
    unsigned char motion[190], timing[45], pose[136];
    unsigned m = 4, t = 25, p = 8;
    unsigned controller = 0x2c51158;
    memcpy(motion, &controller, 4);
    memcpy(timing, first.attention, 4);
    memcpy(timing + 4, first.controller_time, 21);
    memcpy(pose, saved, 8);
    for (unsigned i = 0; i < 2; i++) {
        memcpy(motion + m, first.vectors[i], 72);
        m += 72;
        memcpy(motion + m, saved + 1 + i * 2, 16);
        m += 16;
        memcpy(motion + m, first.mode[i], 4);
        m += 4;
        motion[m++] = first.layer[i];
        memcpy(timing + t, first.bank_time[i], 10);
        t += 10;
        memcpy(pose + p, first.vectors[i], 48);
        p += 48;
        memcpy(pose + p, saved + 1 + i * 2, 16);
        p += 16;
    }
    char mh[381], th[91], ph[273];
    registry_raw_hex(mh, motion, sizeof(motion));
    registry_raw_hex(th, timing, sizeof(timing));
    registry_raw_hex(ph, pose, sizeof(pose));
    status_row row = status_begin(out, capacity);
    status_word(&row, "SHIP_RAW_MOTION_1");
    status_separator(&row, ";");
    status_hex64(&row, "handle", reservation.handle);
    status_uint(&row, "slot", actor);
    status_u64(&row, "tick", tick);
    status_text(&row, "sector_pose_supported", "0");
    status_text(&row, "identity_ok", "1");
    status_text(&row, "stable", "1");
    status_uint(&row, "read_before", first.read);
    status_uint(&row, "write_before", first.write);
    status_uint(&row, "read_after", second.read);
    status_uint(&row, "write_after", second.write);
    status_uint(&row, "unknown_references", unknown);
    status_hex_digits(&row, "reference_flags", flags, 8);
    status_hex64(&row, "parent", saved[0]);
    status_text(&row, "raw_pose", ph);
    status_text(&row, "motion", mh);
    status_text(&row, "timing", th);
    int d = snprintf(detail, detail_capacity,
                     "SHIP_RAW_MOTION_LOCAL_1;runtime=%016llx;refs=%016llx,%016llx,%016llx,%016llx,%016llx",
                     runtime, raw[0], raw[1], raw[2], raw[3], raw[4]);
    *why = "format";
    return status_fits(&row) && d > 0 && (size_t)d < detail_capacity;
}
