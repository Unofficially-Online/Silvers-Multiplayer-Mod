#ifndef X4MP_RUST_JOIN_WORLD
/* Join world part: the admission of versions 7 and 8: ROUTE, PARAM, DOCK. Included by
 * session/join/join_world.h only. */

/* ---- Version 7: ROUTE ---- */
#endif

#ifndef X4MP_RUST_JOIN_WORLD
/* X4's own clear and push of a path vector: each destroyed entry releases its reference's registration, each
 * copy registers its own. */
typedef void (*join_route_clear_fn)(void *vector);
typedef void (*join_route_push_fn)(void *vector, const void *point);
#endif
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: native_calls.rs */
static void join_route_clear_native(void *vector) {
    ((void (*)(void *))(void *)(X4P(JOIN_ROUTE_CLEAR)))(vector);
}
static void join_route_push_native(void *vector, const void *point) {
    ((void (*)(void *, const void *))(void *)(X4P(JOIN_ROUTE_PUSH)))(vector, point);
}
static join_route_clear_fn join_route_clear = join_route_clear_native; /* tests replace them */
static join_route_push_fn join_route_push = join_route_push_native;
#endif /* X4MP_RUST_JOIN_WORLD */
#ifndef X4MP_RUST_JOIN_WORLD /* in Rust: session/join/join_world/admit/flight_routes.rs */
/* The joiner's runtime ID of a carried reference (0 none). *ok 0 when the session's had no portable ID or the
 * joiner no object. */
static uint64_t join_route_runtime(const join_tables *mine, uint64_t portable, uint32_t flags, unsigned slot,
                                   int *ok) {
    if (flags >> slot & 1u) {
        *ok = 0;
        return 0;
    }
    return join_nav_runtime(mine, portable, ok);
}
/* The joiner's entry at `at` as the point names it: a FlightPoint with the mapped reference, no connection,
 * the sub-point (a NavPoint with its mapped reference) exactly when the session's had one, the carried bytes
 * equal. */
static int join_route_equal(uintptr_t at, const join_route_rec *p, uint64_t ref, uint64_t subref) {
    unsigned char entry[JOIN_AGENT_WAYPOINT], sub[JOIN_ROUTE_SUBSIZE], have[JOIN_ROUTE_DATA];
    uintptr_t subp = 0;
    uint64_t id = 0, connection = 0;
    if (join_route_entry(at, entry, sub, &subp) <= 0 || !subp != !(p->flags & JOIN_ROUTE_SUB)) {
        return 0;
    }
    memcpy(&id, entry + 0x10, 8);
    memcpy(&connection, entry + 0x18, 8);
    if (id != ref || connection) {
        return 0;
    }
    if (subp) {
        memcpy(&id, sub + 0x10, 8);
        memcpy(&connection, sub + 0x18, 8);
        if (id != subref || connection) {
            return 0;
        }
    }
    join_route_pack(entry, subp ? sub : NULL, have);
    return !memcmp(have, p->data, JOIN_ROUTE_DATA);
}
/* Both of the joiner's vectors equal the session's points (n their lengths). */
static int join_route_vectors_equal(unsigned char *agent, const join_route_rec *points, const uint16_t n[2],
                                    uint64_t (*refs)[2]) {
    uintptr_t v[2][3];
    uint64_t have[2], room = 0;
    uint32_t k = 0;
    if (!join_flight_vector(agent + JOIN_AGENT_WAYPOINTS, JOIN_AGENT_WAYPOINT, v[0], &have[0], &room) ||
        !join_flight_vector(agent + JOIN_AGENT_PENDING, JOIN_AGENT_WAYPOINT, v[1], &have[1], &room) ||
        have[0] != n[0] || have[1] != n[1]) {
        return 0;
    }
    for (unsigned list = 0; list < 2; list++) {
        for (uint32_t i = 0; i < n[list]; i++, k++) {
            if (!join_route_equal(v[list][0] + (uintptr_t)i * JOIN_AGENT_WAYPOINT, &points[k], refs[k][0],
                                  refs[k][1])) {
                return 0;
            }
        }
    }
    return 1;
}
/* ROUTE into the joiner's Agents (boot phase 3, after AGENT wrote the flags; no pass runs). Per head, the
 * Agent's vectors are cleared and refilled through the engine where they differ (route rebuilt) and read back
 * (route shape when they still differ). Then the Agent's IDs and bytes and the linear model's word are
 * written (route fixed). Counted without touching the Agent: other (a head not carried, a point with a
 * connection), unmapped (a reference without a portable ID or without the joiner's object). */
static int join_admit_route(const join_tables *s, const join_tables *mine) {
    static uint64_t refs[2 * JOIN_ROUTE_POINTS][2];
    static __attribute__((aligned(16))) unsigned char entry[JOIN_AGENT_WAYPOINT], sub[JOIN_ROUTE_SUBSIZE];
    unsigned rows = 0;
    uint32_t j = 0;
    while (j < s->nroute) {
        const join_route_rec *h = &s->route[j++];
        const uint16_t n[2] = {join_route_count(h, 0), join_route_count(h, 1)};
        const join_route_rec *points = s->route + j;
        const uint32_t np = (h->flags & JOIN_ROUTE_OTHER) ? 0u : (uint32_t)n[0] + n[1];
        j += np;
        uint64_t runtime = join_runtime_of(mine, h->portable);
        unsigned char *object = join_object(runtime), *agent = object ? join_nav_agent(object) : NULL;
        if (!object) {
            ++join_rx.route_missing;
            join_world_row(&rows, "route side=session id=%016llx why=missing runtime=%llx",
                           (unsigned long long)h->portable, (unsigned long long)runtime);
            continue;
        }
        if (!agent) {
            ++join_rx.route_shape;
            join_world_row(&rows, "route side=joiner id=%016llx why=shape check=agent",
                           (unsigned long long)h->portable);
            continue;
        }
        uint32_t connections = 0;
        for (uint32_t k = 0; k < np; k++) {
            connections |= points[k].flags & (JOIN_ROUTE_CONN | JOIN_ROUTE_SUB_CONN);
        }
        if ((h->flags & JOIN_ROUTE_OTHER) || connections) {
            ++join_rx.route_other;
            join_world_row(
                    &rows,
                    "route side=session id=%016llx why=other flags=%x points=%x waypoints=%u pending=%u",
                    (unsigned long long)h->portable, h->flags, connections, n[0], n[1]);
            continue;
        }
        int ok = 1;
        uint64_t ids[JOIN_ROUTE_REFS];
        /* the forced reference in the joiner's IDs; never the ship itself */
        const int forced = (h->flags & JOIN_ROUTE_FORCED) != 0;
        const uint64_t override =
                forced ? join_route_runtime(mine, join_route_forced(h), h->flags, JOIN_ROUTE_FORCE_BIT, &ok)
                       : 0;
        if (override && override == runtime) {
            ok = 0;
        }
        for (unsigned i = 0; i < JOIN_ROUTE_REFS; i++) {
            ids[i] = join_route_runtime(mine, h->ref[i], h->flags, i, &ok);
        }
        for (uint32_t k = 0; k < np; k++) {
            for (unsigned i = 0; i < 2; i++) {
                refs[k][i] = join_route_runtime(mine, points[k].ref[i], points[k].flags, i, &ok);
            }
        }
        if (!ok) {
            ++join_rx.route_unmapped;
#ifdef JW_PLANT_FRMAP
            ++join_rx.route_unmapped;
#endif
            join_world_row(
                    &rows,
                    "route side=session id=%016llx why=unmapped flags=%x refs=%llx/%llx/%llx/%llx/%llx",
                    (unsigned long long)h->portable, h->flags, (unsigned long long)h->ref[0],
                    (unsigned long long)h->ref[1], (unsigned long long)h->ref[2],
                    (unsigned long long)h->ref[3], (unsigned long long)h->ref[4]);
            continue;
        }
        unsigned char *model = NULL;
        uintptr_t vtable = 0;
        if ((h->flags & JOIN_ROUTE_LINEAR) &&
            (!join_read(agent + JOIN_AGENT_MODEL, &model, 8) || !model || !join_read(model, &vtable, 8) ||
             vtable != (uintptr_t)X4P(JOIN_FLIGHT_LINEAR))) {
            ++join_rx.route_shape;
            join_world_row(&rows, "route side=joiner id=%016llx why=shape check=model",
                           (unsigned long long)h->portable);
            continue;
        }
        {
            uintptr_t v[3];
            uint64_t have = 0, room = 0;
            if (!join_flight_vector(agent + JOIN_AGENT_WAYPOINTS, JOIN_AGENT_WAYPOINT, v, &have, &room) ||
                !join_flight_vector(agent + JOIN_AGENT_PENDING, JOIN_AGENT_WAYPOINT, v, &have, &room)) {
                ++join_rx.route_shape;
                join_world_row(&rows, "route side=joiner id=%016llx why=shape check=vectors",
                               (unsigned long long)h->portable);
                continue;
            }
        }
        if (!join_route_vectors_equal(agent, points, n, refs)) {
            /* the session's entries copied in order by the engine, which allocates when a vector is full */
            join_route_clear(agent + JOIN_AGENT_WAYPOINTS);
            join_route_clear(agent + JOIN_AGENT_PENDING);
            for (uint32_t k = 0; k < np; k++) {
                const join_route_rec *p = &points[k];
                uintptr_t subp = (p->flags & JOIN_ROUTE_SUB) ? (uintptr_t)sub : 0;
                memset(entry, 0, sizeof(entry));
                memset(sub, 0, sizeof(sub));
                memcpy(entry + 0x10, &refs[k][0], 8);
                memcpy(entry + 0x20, p->data, 0x48);
                memcpy(entry + 0x70, p->data + 0x48, 0x20);
                memcpy(entry + JOIN_ROUTE_SUBPOINT, &subp, 8);
                if (subp) {
                    memcpy(sub + 0x10, &refs[k][1], 8);
                    memcpy(sub + 0x20, p->data + 0x68, 0x40);
                }
                join_route_push(agent + (p->list ? JOIN_AGENT_PENDING : JOIN_AGENT_WAYPOINTS), entry);
            }
            if (!join_route_vectors_equal(agent, points, n, refs)) {
                ++join_rx.route_shape;
                join_world_row(&rows,
                               "route side=joiner id=%016llx why=shape check=rebuilt waypoints=%u pending=%u",
                               (unsigned long long)h->portable, n[0], n[1]);
                continue;
            }
            ++join_rx.route_rebuilt;
#ifdef JW_PLANT_FRREBUILD
            ++join_rx.route_rebuilt;
#endif
        }
        int changed = 0;
        for (unsigned i = 0; i < 4; i++) {
            changed |= join_poke((uintptr_t)agent + join_route_ids_at[i], &ids[1 + i], 8);
        }
        /* an explicit 0 clears a stale override; a head without the flag leaves it alone */
        if (forced && join_poke((uintptr_t)agent + JOIN_AGENT_FORCED_REF, &override, 8)) {
            changed = 1;
        }
        for (unsigned i = 0; i < 6; i++) {
            changed |= join_poke((uintptr_t)agent + join_route_bytes_at[i], h->data + 4 + i, 1);
        }
        changed |= join_poke((uintptr_t)agent + JOIN_ROUTE_F70, h->data + 12, 4);
        if (model) {
            changed |= join_poke((uintptr_t)model + JOIN_FLIGHT_WORD_AT, &ids[0], 8);
        }
        if (changed) {
            ++join_rx.route_fixed;
#ifdef JW_PLANT_FRROUTE
            ++join_rx.route_fixed;
#endif
        }
        ++join_rx.route_applied;
    }
    return 1;
}

/* ---- Version 8: PARAM and DOCK ---- */

/* PARAM into the joiner's Agents by role against its own selectors (boot phase 3: no pass runs): each slot's
 * carried bytes written where they differ, +0x170 mapped to the joiner's runtime ID. An ID the joiner cannot
 * map counts as param unmapped: the joiner's ID is kept, the rest written. Rows name the first differing
 * word. */
static int join_admit_param(const join_tables *s, const join_tables *mine) {
    unsigned rows = 0, read = 0, write = 0;
    unsigned char own[JOIN_PARAM_SPAN];
    const int selectors = join_param_selectors(&read, &write);
    for (uint32_t i = 0; i < s->nparam; i++) {
        const join_param_rec *r = &s->param[i];
        uint64_t runtime = join_runtime_of(mine, r->portable);
        unsigned char *object = join_object(runtime), *agent = object ? join_nav_agent(object) : NULL;
        if (!object) {
            ++join_rx.param_missing;
            join_world_row(&rows, "param side=session id=%016llx why=missing runtime=%llx",
                           (unsigned long long)r->portable, (unsigned long long)runtime);
            continue;
        }
        if (!agent || !selectors) {
            ++join_rx.param_shape;
            join_world_row(&rows, "param side=joiner id=%016llx why=shape check=%s",
                           (unsigned long long)r->portable, agent ? "selectors" : "agent");
            continue;
        }
        int fixed = 0, unmapped = 0, first_role = -1;
        unsigned first_at = 0;
        uint32_t first_s = 0, first_j = 0;
        for (unsigned role = 0; role < JOIN_PARAM_ROLES; role++) {
            unsigned char *slot = agent + join_param_offset(role, read, write), want[JOIN_PARAM_SPAN];
            const unsigned char *b = r->slot[role];
            uint64_t portable = 0, id = 0;
            int ok = 1;
            memcpy(&portable, b + JOIN_PARAMB_ID, 8);
            if (!join_read(slot, own, sizeof(own))) {
                fixed = -1;
                break;
            }
            memcpy(want, own, sizeof(want));
            memcpy(want, b, JOIN_PARAM_OBJECT);
            join_param_pad_copy(want, own);
            memcpy(want + JOIN_PARAM_VECTOR, b + JOIN_PARAMB_VECTOR, 16);
            memcpy(want + JOIN_PARAM_TIME, b + JOIN_PARAMB_TIME, 8);
            memcpy(want + JOIN_PARAM_TAIL, b + JOIN_PARAMB_TAIL, JOIN_PARAM_TAIL_LEN);
            id = join_route_runtime(mine, portable, r->flags, role, &ok);
            if (ok) {
                memcpy(want + JOIN_PARAM_ID, &id, 8);
            } else {
                unmapped = 1;
            }
            if (!memcmp(want, own, sizeof(want))) {
                continue;
            }
            if (first_role < 0) {
                for (unsigned at = 0; at < JOIN_PARAM_SPAN; at += 4) {
                    if (memcmp(want + at, own + at, 4)) {
                        first_role = (int)role;
                        first_at = at;
                        memcpy(&first_s, want + at, 4);
                        memcpy(&first_j, own + at, 4);
                        break;
                    }
                }
            }
            if (role == 2 && memcmp(want + JOIN_PARAM_TURN, own + JOIN_PARAM_TURN, 12)) {
                ++join_rx.param_turn;
#ifdef JW_PLANT_FRTURN
                ++join_rx.param_turn;
#endif
            }
            ++*(role == 0 ? &join_rx.param_read : role == 1 ? &join_rx.param_write : &join_rx.param_own);
            join_poke((uintptr_t)slot, want, sizeof(want));
            fixed = 1;
        }
        if (fixed < 0) {
            ++join_rx.param_shape;
            join_world_row(&rows, "param side=joiner id=%016llx why=shape check=slot",
                           (unsigned long long)r->portable);
            continue;
        }
        if (unmapped) {
            ++join_rx.param_unmapped;
#ifdef JW_PLANT_FRPARAM
            ++join_rx.param_unmapped;
#endif
            join_world_row(&rows, "param side=session id=%016llx why=unmapped flags=%x",
                           (unsigned long long)r->portable, r->flags);
        }
        if (fixed) {
            ++join_rx.param_fixed;
            join_world_row(&rows, "param side=joiner id=%016llx why=values first=%s+%x:%08x/%08x",
                           (unsigned long long)r->portable, join_param_roles[first_role < 0 ? 0 : first_role],
                           first_at, first_s, first_j);
        }
        ++join_rx.param_applied;
    }
    return 1;
}
/* DOCK into the joiner's dock and undock controllers of the session's kind: every census field compared, the
 * record written when one differs. Only the x, y, z lanes of each vector; the w lanes are padding. */
static int join_admit_dock(const join_tables *s, const join_tables *mine) {
    unsigned rows = 0;
    for (uint32_t i = 0; i < s->ndock; i++) {
        const join_dock_rec *r = &s->dock[i];
        uint64_t runtime = join_runtime_of(mine, r->portable);
        unsigned char *object = join_object(runtime), *controller = NULL;
        uintptr_t vtable = 0;
        if (!object) {
            ++join_rx.dock_missing;
            join_world_row(&rows, "dock side=session id=%016llx why=missing runtime=%llx",
                           (unsigned long long)r->portable, (unsigned long long)runtime);
            continue;
        }
        uint32_t kind = 0;
        if (join_read(object + JOIN_CONTROLLER, &controller, 8) && controller &&
            join_read(controller, &vtable, 8) && vtable >= (uintptr_t)image &&
            vtable < (uintptr_t)X4P(JOIN_FLIGHT_IMAGE)) {
            kind = (uint32_t)(X4R(vtable));
        }
        if (kind != r->kind) {
            ++join_rx.dock_kind;
            join_world_row(&rows, "dock side=joiner id=%016llx why=kind kind=%x/%x",
                           (unsigned long long)r->portable, r->kind, kind);
            continue;
        }
        join_dock_rec own;
        memset(&own, 0, sizeof(own));
        own.portable = r->portable;
        if (!join_dock_read(controller, object, kind, &own)) {
            ++join_rx.dock_shape;
            join_world_row(&rows, "dock side=joiner id=%016llx why=shape", (unsigned long long)r->portable);
            continue;
        }
        if (memcmp(&own, r, sizeof(own))) {
            const int undock = kind == UNDOCK_CONTROLLER_VTABLE;
            const unsigned vectors = undock ? 8u : JOIN_DOCK_VECTORS;
            join_world_row(&rows, "dock side=joiner id=%016llx why=values time=%016llx/%016llx",
                           (unsigned long long)r->portable, (unsigned long long)r->time,
                           (unsigned long long)own.time);
            for (unsigned k = 0; k < vectors; k++) {
                join_poke((uintptr_t)controller + join_dock_at(k), r->xyz + 3 * k, 12);
            }
            join_poke((uintptr_t)controller + 0x60, &r->time, 8);
            join_poke((uintptr_t)controller + (undock ? 0xc0u : 0x120u), &r->animation, 4);
            join_poke((uintptr_t)controller + (undock ? 0xc4u : 0x124u), r->option, undock ? 1u : 2u);
            ++join_rx.dock_fixed;
#ifdef JW_PLANT_FRDOCK
            ++join_rx.dock_fixed;
#endif
        }
        ++join_rx.dock_applied;
    }
    return 1;
}
#endif /* X4MP_RUST_JOIN_WORLD */
