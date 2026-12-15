/* Join world part: a docking ship's change of reference, read only (native_gate_join_probe_roles trace, the
 * JOIN_AVDC_FRAME rows' approach=; release b77be793d). Live C in both builds, as the AVDC rows that print it
 * (avoidance.h). The motion watch hashes the first waypoint's transform, but the choice also uses fields following
 * it and can take the steering model's first point instead. */

typedef struct {
    uint64_t count, id, key;
    uint32_t kind, range, clearance;
    unsigned enabled, connected;
} join_dock_point;

/* The first FlightPoint of a vector {begin, end, capacity}: its count, reference (as a portable key), kind, flags
 * and limits. 0 for a malformed vector or a point of another type; a valid empty vector is 1 with count 0. */
static int join_dock_first_point(const unsigned char *vector, join_dock_point *p) {
    uintptr_t v[3], vt, connection;
    uint64_t room;
    unsigned char point[JOIN_AGENT_WAYPOINT];
    memset(p, 0, sizeof(*p));
    if (!join_flight_vector(vector, JOIN_AGENT_WAYPOINT, v, &p->count, &room)) {
        return 0;
    }
    if (!p->count) {
        return 1;
    }
    if (!join_read((void *)v[0], point, sizeof(point))) {
        return 0;
    }
    memcpy(&vt, point, 8);
    if (vt != (uintptr_t)X4P(JOIN_ROUTE_POINT_VT)) {
        return 0;
    }
    memcpy(&p->id, point + 0x10, 8);
    memcpy(&connection, point + 0x18, 8);
    memcpy(&p->kind, point + 0x60, 4);
    p->enabled = point[0x79];
    p->connected = connection != 0;
    memcpy(&p->range, point + 0x88, 4);
    memcpy(&p->clearance, point + 0x8c, 4);
    p->key = join_nav_key(p->id);
    return 1;
}

/* The published chain used by a pathing worker may have a different parent or pose from the live hierarchy.
 * Stop before the common area. Mix only portable IDs and the xyz lanes of each pose, never pointers or padding.
 * An incomplete chain stays distinguishable from a valid empty one. */
static int join_dock_published(const unsigned char *object, uint64_t area, unsigned view, uint64_t *hash) {
    uint64_t h = 0xcbf29ce484222325ULL;
    if (view > 1 || !area) {
        return 0;
    }
    for (unsigned depth = 0; object && depth < 16; depth++) {
        uint64_t id, key;
        if (!join_read(object + 8, &id, 8) || !id) {
            return 0;
        }
        if (id == area) {
            *hash = h;
            return 1;
        }
        key = join_nav_key(id);
        const unsigned char *slot = object + 0xe0 + view * 0x80, *pose, *parent;
        unsigned char matrix[64];
        if (!key || !join_read(slot, &parent, 8) || !parent || !join_read(slot + 0x28, &pose, 8) || !pose ||
            !join_read(pose, matrix, sizeof(matrix))) {
            return 0;
        }
        h = join_avdc_fnv(h, &key, sizeof(key));
        for (unsigned i = 0; i < 4; i++) {
            h = join_avdc_fnv(h, matrix + i * 16, 12);
        }
        object = parent;
    }
    return 0;
}

/* Snapshot at the boundary, not a prediction of which test the next step takes. Report both point sources, the
 * active reference and the ship. Unavailable bits correspond to the three published hashes in that order (ship,
 * waypoint, active), then unmapped waypoint and steering point. The Agent's area and active references at
 * x4_agent_route_id_words[0] and [2] (C's join_route_ids_at); the published view bank X4's view cache index. */
static int join_dock_approach(const unsigned char *agent, char *out, size_t cap) {
    const unsigned char *model, *owner, *back;
    uintptr_t vt;
    uint64_t area, active;
    uint32_t view;
    join_dock_point route, steer;
    if (!agent || !join_read(agent + JOIN_AGENT_MODEL, &model, 8) || !model || !join_read(model, &vt, 8) ||
        vt != (uintptr_t)X4P(JOIN_STEER_VTABLE) || !join_read(model + JOIN_FLIGHT_OWNER, &back, 8) ||
        back != agent || !join_read(agent + PATH_DET_AGENT_OWNER, &owner, 8) || !owner ||
        !join_read(agent + x4_agent_route_id_words[0], &area, 8) ||
        !join_read(agent + x4_agent_route_id_words[2], &active, 8) ||
        !join_dock_first_point(agent + JOIN_AGENT_WAYPOINTS, &route) ||
        !join_dock_first_point(model + JOIN_STEER_PATH, &steer)) {
        return 0;
    }
    uint64_t ship = 0, point = 0, ref = 0;
    unsigned missing = (route.id && !route.key ? 8u : 0u) | (steer.id && !steer.key ? 16u : 0u);
    if (!join_read(X4P(X4_RVA_COMPONENT_VIEW_CACHE_INDEX), &view, 4)) {
        view = 2;
    }
    if (!join_dock_published(owner, area, view, &ship)) {
        missing |= 1u;
    }
    if (route.id && !join_dock_published(join_object(route.id), area, view, &point)) {
        missing |= 2u;
    }
    if (active == route.id) {
        ref = point;
        if (missing & 2u) {
            missing |= 4u;
        }
    } else if (active && !join_dock_published(join_object(active), area, view, &ref)) {
        missing |= 4u;
    }
    const int n =
            snprintf(out, cap,
                     "waypoint=%llu/%llx/%x/%u/%u limits=%08x/%08x steering=%llu/%llx "
                     "published=%016llx/%016llx/%016llx unavailable=%x",
                     (unsigned long long)route.count, (unsigned long long)route.key, route.kind,
                     route.enabled, route.connected, route.range, route.clearance,
                     (unsigned long long)steer.count, (unsigned long long)steer.key, (unsigned long long)ship,
                     (unsigned long long)point, (unsigned long long)ref, missing);
    return n > 0 && (size_t)n < cap ? n : 0;
}
