/* Motion watch, part: one ship's row, read each step in slot 6 after the pathing join, and the frame that
 * resolves the watched IDs and fills the ring. */

/* The PathingManager's (0x6cf21c8) agent for a runtime ID, as UpdatePathing reads it at 0xe8c45d (Linux
 * 0x13d0b50): the tree at manager+0x130 (Linux +0x260), a node's left +0x8, right +0x10, key +0x20, agent
 * +0x28; NULL none. */
static const unsigned char *motion_watch_agent_of(uint64_t id) {
    const unsigned char *manager = NULL, *node = NULL, *best, *next, *agent = NULL;
    uint64_t key;
    if (!read_local(X4P(0x6cf21c8), &manager, 8) || !manager) {
        return NULL;
    }
    const unsigned char *head = manager + 0x130;
    if (!read_local(head + 8, &node, 8)) {
        return NULL;
    }
    best = head;
    for (unsigned depth = 0; node; depth++) {
        if (depth >= 64u || !read_local(node + 0x20, &key, 8)) {
            return NULL;
        }
        if (key < id) {
            if (!read_local(node + 0x10, &next, 8)) {
                return NULL;
            }
        } else {
            best = node;
            if (!read_local(node + 8, &next, 8)) {
                return NULL;
            }
        }
        node = next;
    }
    if (best == head || !read_local(best + 0x20, &key, 8) || id < key ||
        !read_local(best + 0x28, &agent, 8)) {
        return NULL;
    }
    return agent;
}
/* pt_map=: the first of the first path point's reference and its parents (+0x70) with an agent in the
 * manager's tree (UpdatePathing's [rbp+0x450]: the point's own agent or, on a miss, an ancestor's;
 * agent+0xf33 is set when it has one): the depth and the agent owner's (+0xef0) portable key; none/0 when
 * none of 9 levels has one. */
static void motion_watch_point_agent(uint64_t id, motion_watch_row_t *r) {
    r->pt_depth = 0xffu;
    r->pt_owner = 0;
    unsigned char *object = id ? motion_watch_lookup(id) : NULL;
    const unsigned char *found = NULL;
    unsigned depth = 0;
    for (; id && depth <= 8u; depth++) {
        if ((found = motion_watch_agent_of(id))) {
            break;
        }
        unsigned char *parent = NULL;
        if (!object || !read_local(object + 0x70, &parent, 8) || !parent || !read_local(parent + 8, &id, 8) ||
            !id) {
            return;
        }
        object = parent;
    }
    if (!found) {
        return;
    }
    const unsigned char *owner = NULL;
    uint64_t owner_id = 0;
    unsigned klass;
    if (read_local(found + 0xef0, &owner, 8) && owner) {
        read_local(owner + 8, &owner_id, 8);
    }
    r->pt_depth = depth;
    r->pt_owner = owner_id ? world_identity_key(owner_id, &klass) : 0;
}
/* The agent's path: count and the first FlightPoint (flags 16 and 32). */
static void motion_watch_path(const unsigned char *agent, motion_watch_row_t *r) {
    unsigned char *begin = NULL, *end = NULL;
    if (!read_local(agent + 0x6a8, &begin, 8) || !read_local(agent + 0x6b0, &end, 8) || end < begin ||
        (size_t)(end - begin) % MOTION_PATH_STRIDE ||
        (size_t)(end - begin) / MOTION_PATH_STRIDE > MOTION_PATH_MAX) {
        return;
    }
    r->path_count = (uint32_t)((size_t)(end - begin) / MOTION_PATH_STRIDE);
    r->flags |= 16;
    if (r->path_count && read_local(begin + 0x10, r->path0, 0x50)) {
        uint64_t ref, connection;
        memcpy(&ref, r->path0, 8);
        memcpy(&connection, r->path0 + 8, 8);
        r->path_ref = motion_watch_ref(ref);
        r->path_conn = connection != 0;
        memset(r->path0, 0, 16);
        r->flags |= 32;
        motion_watch_point_agent(ref, r);
    }
}
/* One row from a resolved object; 0 when the layout does not match (counted). */
static int motion_watch_read(const unsigned char *object, uint64_t saved, uint64_t tick,
                             motion_watch_row_t *r, void **agent_out) {
    memset(r, 0, sizeof(*r));
    r->tick = tick;
    r->saved = saved;
    r->ctrl_vt = r->model_vt = 0xffffffffu;
    r->target_ref = r->path_ref = r->leader = r->wingman0 = r->parent = motion_watch_ref(0);
    r->pt_depth = 0xffu;
    if (agent_out) {
        *agent_out = NULL;
    }
    unsigned char *ctrl = NULL, *back = NULL, *slots = NULL, *agent = NULL, *model = NULL, *parent = NULL;
    void *vt = NULL;
    uint64_t parent_id = 0;
    if (!read_local(object + 0x1ec, &r->attention, 4)) {
        return 0;
    }
    if (read_local(object + 0x70, &parent, 8) && parent && read_local(parent + 8, &parent_id, 8)) {
        r->parent = motion_watch_ref(parent_id);
    }
    if (read_local(object + 0x3b0, r->ship_ext, 4) && read_local(object + 0x3c8, r->ship_ext + 4, 1)) {
        r->flags |= 512;
    }
    if (!read_local(object + 0x200, &ctrl, 8) || !ctrl || !read_local(ctrl, &vt, 8)) {
        return 1; /* no controller: attention only */
    }
    r->ctrl_vt = motion_watch_rva(vt);
    /* Docking and undocking replace navigation: their evaluator's inputs (determinism/flight/dock.h), exact
     * bits. */
    if (vt == (void *)(X4P(DOCK_CONTROLLER_VTABLE)) || vt == (void *)(X4P(UNDOCK_CONTROLLER_VTABLE))) {
        if (dock_controller_state(ctrl, (void *)object, r->dock)) {
            r->flags |= 2048;
        } else {
            r->dock[0] = 0;
        }
        return 1;
    }
    /* Another controller whose state the census hashes (world_hash_motion: its vt+0x30 getter reads four
     * vectors at +0x10 or +0x20): those 0x40 bytes raw as cache= (flag 16384). */
    {
        uintptr_t getter = 0;
        if (read_local((const unsigned char *)vt + 0x30, &getter, 8) &&
            (getter == (uintptr_t)(X4P(0x10ba20)) || getter == (uintptr_t)(X4P(0x46ff70))) &&
            read_local(ctrl + (getter == (uintptr_t)(X4P(0x10ba20)) ? 0x10 : 0x20), r->cache, 0x40)) {
            r->flags |= 16384;
            return 1;
        }
    }
    /* The occupied ship's PlayerController (or a stock slot's copy) has the NavigationController's layout
     * here: +0x28 the ship, +0x30 the Agent's pathing state slots (agent+0xad0), +0x40 the Agent
     * (players/input/pilot_inputs.h and the stock slot actors read it so); flag 8192 says which. */
    const int player = pslot_canonical_vtable((uintptr_t)vt) == (uintptr_t)(X4P(PSLOT_VTABLE));
    if ((vt != (void *)(X4P(MOTION_WATCH_NAV_VTABLE)) && !player) || !read_local(ctrl + 0x28, &back, 8) ||
        back != object) {
        return 1;
    }
    r->flags |= player ? (1 | 8192) : 1;
    if (read_local(X4P(MOTION_WATCH_INDEX), &r->index, 4) && read_local(ctrl + 0x30, &slots, 8) && slots &&
        read_local(slots, r->slot[0], 0x60) && read_local(slots + 0x1a0, r->slot[1], 0x60)) {
        r->flags |= 2;
    }
    /* slotx=: the rest of each slot's 0x1a0 bytes past cur='s first 0x60 (velocities, accelerations, the
     * step's own working values), hashed. */
    if (r->flags & 2u) {
        for (unsigned k = 0; k < 2u; k++) {
            unsigned char rest[0x140];
            r->slotx[k] = read_local(slots + 0x1a0u * k + 0x60u, rest, sizeof(rest))
                                  ? motion_fnv(MOTION_FNV_BASIS, rest, sizeof(rest))
                                  : 0u;
        }
    }
    if (read_local(ctrl + 0x60, r->cache, 0x40)) {
        r->flags |= 4;
    }
    if (!read_local(ctrl + 0x40, &agent, 8) || !agent || !read_local(agent + 0xef0, &back, 8) ||
        back != object) {
        return 1;
    }
    if (agent_out) {
        *agent_out = agent;
    }
    motion_watch_path(agent, r);
    if (motion_watch_agent_ext(agent, r->agent_ext)) {
        r->flags |= 64;
    }
    uint32_t index2 = 0;
    if (read_local(X4P(MOTION_PATHING_INDEX2), &index2, 4) && (r->index & ~1u) == 0 && (index2 & ~1u) == 0 &&
        motion_fp_fields(agent + r->index * 0x1a0u, r->fp) &&
        motion_fp_fields(agent + index2 * 0x1a0u, r->fp + 16) &&
        motion_fp_fields(agent + 0x340, r->fp + 32)) {
        r->flags |= 1024;
    }
    unsigned char *formation = NULL, *slot = NULL, *leader = NULL, *leader_object = NULL;
    uint64_t leader_id = 0;
    if (read_local(agent + 0xf20, &formation, 8) && formation) {
        r->formation = 1;
        if (read_local(formation + 0x48, &slot, 8) && slot && read_local(slot, &leader, 8) && leader) {
            if (motion_watch_agent_ext(leader, r->leader_ext)) {
                r->flags |= 128;
            }
            if (read_local(leader + 0xef0, &leader_object, 8) && leader_object &&
                read_local(leader_object + 8, &leader_id, 8)) {
                r->leader = motion_watch_ref(leader_id);
            }
        }
    }
    unsigned char *led = NULL, *begin = NULL, *end = NULL, *wingman = NULL, *wingman_object = NULL;
    uint64_t wingman_id = 0;
    if (read_local(agent + 0xf18, &led, 8) && led && read_local(led + 0x48, &begin, 8) &&
        read_local(led + 0x50, &end, 8) && end >= begin && (size_t)(end - begin) <= 0x1000) {
        r->wingmen = (uint32_t)((size_t)(end - begin) / 8);
        if (r->wingmen && read_local(begin, &wingman, 8) && wingman &&
            read_local(wingman + 0xef0, &wingman_object, 8) && wingman_object &&
            read_local(wingman_object + 8, &wingman_id, 8)) {
            r->wingman0 = motion_watch_ref(wingman_id);
        }
        for (uint32_t k = 0; k < r->wingmen && k < 8u; k++) {
            unsigned char *w = NULL, *wo = NULL;
            uint64_t wid = 0;
            if (read_local(begin + 8 * k, &w, 8) && w && read_local(w + 0xef0, &wo, 8) && wo &&
                read_local(wo + 8, &wid, 8)) {
                r->wings[k] = motion_watch_ref(wid).key;
            }
        }
    }
    if (read_local(agent + 0xf10, &model, 8) && model && read_local(model, &vt, 8)) {
        r->model_vt = motion_watch_rva(vt);
        if (read_local(model + 0x20, r->target, 0x50)) {
            uint64_t ref;
            memcpy(&ref, r->target + 0x40, 8);
            r->target_ref = motion_watch_ref(ref);
            memset(r->target + 0x40, 0, 8);
            r->flags |= 8;
        }
        /* Only the model's own bytes (sizes as X4 allocates them): beyond them lies neighbouring heap, which
         * differs per client. */
        const uint32_t own = r->model_vt == 0x2c4f7d0u   ? 0u
                             : r->model_vt == 0x2c4f6f0u ? 0x30u
                             : r->model_vt == 0x2c4f8d0u ? 0x50u
                                                         : 0x70u; /* Forced, Highway, MassTraffic */
        if (!own || read_local(model + 0x70, r->model_ext, own)) {
            r->flags |= 256;
        }
        /* Highway: padding at +0x87 and +0x98..+0x9f, never written */
        if (r->model_vt == 0x2c4f6f0u) {
            r->model_ext[0x17] = 0;
            memset(r->model_ext + 0x28, 0, 8);
        }
        if (r->model_vt == MOTION_LINEAR_VTABLE) {
            memset(r->model_ext + 0x3c, 0, 4); /* Linear: padding at +0xac..+0xaf, never written */
        }
        /* Steering: behaviour pointers +0x70/+0x78, avoidance vector +0x90..+0xa7 */
        if (r->model_vt == MOTION_FLIGHT_VTABLE) {
            memset(r->model_ext, 0, 0x10);
            memset(r->model_ext + 0x20, 0, 0x18);
            /* +0xb4..+0xb7: padding the constructor never writes, stale heap per process */
            memset(r->model_ext + 0x44, 0, 4);
            motion_flight_fields(model, r);
            read_local(model, r->model_raw, MOTION_MODEL_RAW);
            for (unsigned b = 0; b < 2; b++) {
                unsigned char *beh = NULL;
                void *bvt = NULL;
                r->beh_vt[b] = 0;
                if (read_local(model + 0x70 + 8 * b, &beh, 8) && beh && read_local(beh, &bvt, 8)) {
                    r->beh_vt[b] = motion_watch_rva(bvt);
                    read_local(beh, r->beh_raw[b], MOTION_BEHAVIOUR_RAW);
                }
            }
        }
        /* Spline: the deques' proxy and map pointers (+0x70/+0x78, +0x98/+0xa0) */
        if (r->model_vt == MOTION_SPLINE_VTABLE) {
            memset(r->model_ext, 0, 16);
            memset(r->model_ext + 0x28, 0, 16);
            motion_spline_fields(model, r);
        }
    }
    return 1;
}
/* Slot 6 of every admitted frame. */
static int motion_watch_frame(uint64_t tick) {
    if (!motion_watch_armed) {
        return 1;
    }
    if (!stats.active || GetCurrentThreadId() != ui_thread || tick != stats.issued) {
        return 0;
    }
    motion_zone_expire();
    void *map = NULL;
    motion_watch_find_fn find = (motion_watch_find_fn)(void *)(X4P(0xced70));
    if (!read_local(X4P(0x6cf1500), &map, 8) || !map) {
        ++motion_watch_misses;
        return 1;
    }
    for (unsigned i = 0; i < motion_watch_count; i++) {
        if (motion_watch_member[i] && !motion_watch_saved[i]) {
            continue; /* a free member slot */
        }
        /* A created key (CREATED_BIT: a ship built in the session) has no saved identity. */
        if (!motion_watch_runtime[i]) {
            motion_watch_runtime[i] = motion_watch_saved[i] & CREATED_BIT
                                              ? created_runtime_of(motion_watch_saved[i])
                                              : pilot_reverse(motion_watch_saved[i]);
        }
        uint64_t id = 0;
        unsigned char *object = motion_watch_runtime[i] ? find(map, motion_watch_runtime[i], 4) : NULL;
        if (!object || !read_local(object + 8, &id, 8) || id != motion_watch_runtime[i]) {
            if (motion_watch_member[i]) {
                motion_zone_leave(i);
                ++motion_zone_gone;
                continue;
            }
            ++motion_watch_misses;
            continue;
        }
        LONG64 index = InterlockedIncrement64(&motion_watch_rows) - 1;
        void *agent = NULL;
        if (!motion_watch_read(object, motion_watch_saved[i], tick,
                               &motion_watch_ring[(uint64_t)index % MOTION_WATCH_RING], &agent)) {
            ++motion_watch_misses;
        }
        motion_watch_agent[i] = agent;
    }
    return 1;
}
