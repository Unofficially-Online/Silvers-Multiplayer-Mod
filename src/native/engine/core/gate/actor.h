/* Gate, part: gate.actor: one sampled ship's state (diagnostic). */
#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (actors_sample) */
/* The navigation buffers before a UI transform getter refreshes its cache; no raw pointer enters a row. */
static int actor_unavailable(lua_State *L, const char *stage, const void *detail) {
    uintptr_t value = (uintptr_t)detail, base = (uintptr_t)image;
    unsigned long long rva =
            value >= base && X4RB(base, value) < 0x6fa9000 ? (unsigned long long)(X4RB(base, value)) : 0;
    char message[128];
    int n = snprintf(message, sizeof(message), "stage=%s detail_rva=%llx", stage, rva);
    p_lua_pushnil(L);
    p_lua_pushlstring(L, message, (size_t)n);
    return 2;
}
static int lua_dock_actor(lua_State *L, unsigned char *object, unsigned char *controller, double actor) {
    uint64_t hull, id;
    unsigned attention;
    char shield[192], dock[512], out[1024];
    if (!actor_number_is_ship(actor) || actor_components[(unsigned)actor - 1] != object ||
        !read_local(object + 8, &id, 8) || id != actor_ids[(unsigned)actor - 1] || !dock_state_pins() ||
        !dock_controller_state(controller, object, dock) || !read_local(object + 0x280, &hull, 8) ||
        !read_local(object + 0x1ec, &attention, 4) || !shield_state(object, shield)) {
        return actor_unavailable(L, "dock_state", NULL);
    }
    double refresh = p_lua_tonumber(L, 3);
    if (refresh != 0 && (refresh != 1 || !boot_mode || boot_phase != 3 || !shield_refresh_native(object) ||
                         !shield_state(object, shield))) {
        ++shield_refresh_failures;
        return actor_unavailable(L, "dock_shield", NULL);
    }
    int n = snprintf(out, sizeof(out),
                     "attention=%u;hull_bits=%016llx;shield=%s;controller=dock;dock_state=%s", attention,
                     (unsigned long long)hull, shield, dock);
    p_lua_pushlstring(L, out, (size_t)n);
    return 1;
}
static int lua_actor(lua_State *L) {
    double number = p_lua_tonumber(L, 1);
    if (!stats.active || GetCurrentThreadId() != ui_thread || !isfinite(number) || number < 1 ||
        number > 2199023255551.0 || floor(number) != number ||
        !hash_ok(X4P(0xced70), 32, "de126e38d2532250fc386f851f355cdb4812bf6b4507ace0549728e27505f268")) {
        return actor_unavailable(L, "guard", NULL);
    }
    typedef void *(*find_fn)(void *, uint64_t, unsigned);
    void *map = *(void **)(X4P(0x6cf1500));
    find_fn find = actor_find_override ? actor_find_override : (find_fn)(X4P(0xced70));
    unsigned char *object = map ? find(map, (uint64_t)number, 4) : NULL;
    unsigned char object_data[0x288], ctrl_data[0xc0];
    if (!sample_read(object, object_data, sizeof(object_data))) {
        return actor_unavailable(L, "object_read", NULL);
    }
    unsigned char *controller;
    memcpy(&controller, object_data + 0x200, 8);
    if (!sample_read(controller, ctrl_data, sizeof(ctrl_data))) {
        return actor_unavailable(L, "controller_read", NULL);
    }
    void *vtable;
    memcpy(&vtable, ctrl_data, 8);
    double actor = p_lua_tonumber(L, 2);
    if (snapshot_configured && actor >= 1 && actor <= 12 && floor(actor) == actor &&
        (!snapshot_actors[(unsigned)actor - 1].enrolled || actor_components[(unsigned)actor - 1] != object ||
         actor_ids[(unsigned)actor - 1] != (uint64_t)number)) {
        return actor_unavailable(L, "snapshot_enrollment", NULL);
    }
    if (actor_number_is_ship(actor) && actor_role((unsigned)actor) == ACTOR_DYNAMIC_SHIP &&
        (!dynamic_ships[(unsigned)actor - ACTOR_DYNAMIC_FIRST].prepared_tick ||
         actor_components[(unsigned)actor - 1] != object ||
         actor_ids[(unsigned)actor - 1] != (uint64_t)number)) {
        return actor_unavailable(L, "dynamic_enrollment", NULL);
    }
    if (vtable == X4P(DOCK_CONTROLLER_VTABLE) || vtable == X4P(UNDOCK_CONTROLLER_VTABLE)) {
        return lua_dock_actor(L, object, controller, actor);
    }
    /* A slot's PlayerController derives from NavigationController: the same fields on the same Agent. */
    int slot_controller = pslot_vtable_is_copy((uintptr_t)vtable);
    if (vtable != X4P(0x2c51158) && !slot_controller) {
        return actor_unavailable(L, "controller_type", vtable);
    }
    unsigned char *slots;
    memcpy(&slots, ctrl_data + 0x30, 8);
    if (actor_number_is_ship(actor)) {
        actor_components[(unsigned)actor - 1] = object;
        memcpy(&actor_ids[(unsigned)actor - 1], object_data + 8, 8);
        if (gravidar_initial && !gravidar_register((unsigned)actor)) {
            finish(64);
            return actor_unavailable(L, "radar_registration", NULL);
        }
        if (agent_installed && slots) {
            agent_samples[(unsigned)actor - 1].agent = slots - 0xad0;
        }
        if (params_enabled && !params_done[(unsigned)actor - 1]) {
            unsigned char *parameters;
            memcpy(&parameters, ctrl_data + 0x40, 8);
            unsigned write_index = *(unsigned *)(X4P(0x2f4b6f4));
            if (!slots || parameters != slots - 0xad0 || write_index > 1 ||
                !agent_identity((unsigned)actor - 1, parameters) ||
                !params_once((params_fn)(X4P(0xea1e80)), (unsigned)actor, controller,
                             parameters + write_index * 0x1a0)) {
                finish(36);
                return actor_unavailable(L, "parameter_initialization", NULL);
            }
        }
    }
    int registered = 0;
    if (flight_installed && actor_number_is_ship(actor)) {
        registered = flight_register((unsigned)actor, slots);
    }
    unsigned index = *(unsigned *)(X4P(0x38f4ee4));
    if (index > 1) {
        return actor_unavailable(L, "state_index", NULL);
    }
    uint32_t state[2][24], cache[16];
    double hull;
    unsigned attention;
    for (unsigned i = 0; i < 2; i++) {
        if (!sample_read(slots + i * 0x1a0, state[i], sizeof(state[i]))) {
            return actor_unavailable(L, "state_read", NULL);
        }
    }
    memcpy(cache, ctrl_data + 0x60, sizeof(cache));
    memcpy(&hull, object_data + 0x280, 8);
    memcpy(&attention, object_data + 0x1ec, 4);
    char out[6144];
    int n = snprintf(out, sizeof(out), "attention=%u;hull=%.17g;index=%u;current=", attention, hull, index);
    n += hex_words(out + n, sizeof(out) - (size_t)n, state[index], 24);
    n += snprintf(out + n, sizeof(out) - (size_t)n, ";previous=");
    n += hex_words(out + n, sizeof(out) - (size_t)n, state[1 - index], 24);
    n += snprintf(out + n, sizeof(out) - (size_t)n, ";cache=");
    n += hex_words(out + n, sizeof(out) - (size_t)n, cache, 16);
    uint64_t hull_bits;
    memcpy(&hull_bits, &hull, 8);
    char shield[192];
    /* native_gate_world_hash_shields: a shield read as the census does (a full recharge is max, time 0). */
    double shield_now = 0;
    const double *shield_at = NULL;
    {
        void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
        if (shield_canonical && tls && tls[0] &&
            read_local((unsigned char *)tls[0] + 0x300, &shield_now, 8) && isfinite(shield_now)) {
            shield_at = &shield_now;
        }
    }
    int shield_ok = shield_state_at(object, shield, shield_at);
    double refresh = p_lua_tonumber(L, 3);
    if (refresh != 0) {
        if (refresh != 1 || !boot_mode || boot_phase != 3 || !actor_number_is_ship(actor) || !shield_ok ||
            !shield_refresh_native(object) ||
            !shield_state_at(object, shield, shield_at)) { /* the session's call: read again as the first */
            ++shield_refresh_failures;
            return actor_unavailable(L, "shield_refresh", NULL);
        }
    }
    n += snprintf(out + n, sizeof(out) - (size_t)n, ";hull_bits=%016llx;shield=%s",
                  (unsigned long long)hull_bits, shield_ok ? shield : "unavailable");
    if (flight_initial) {
        uint32_t angles[2];
        flight_sample *s = registered ? &flight_samples[(unsigned)actor - 1] : NULL;
        if (s && sample_read((unsigned char *)s->model + 0x33c, angles, 8)) {
            n += snprintf(out + n, sizeof(out) - (size_t)n, ";steering=%llu:%08x:%08x",
                          (unsigned long long)s->init_generation, angles[0], angles[1]);
        } else {
            void *model, *model_vtable;
            uint64_t generation =
                    (actor_number_is_ship(actor)) ? flight_samples[(unsigned)actor - 1].init_generation : 0;
            if (!slots || !sample_read(slots - 0xad0 + 0xf10, &model, 8)) {
                return actor_unavailable(L, "steering_model_read", NULL);
            }
            if (!model) {
                n += snprintf(out + n, sizeof(out) - (size_t)n, ";steering=none:%llu",
                              (unsigned long long)generation);
            } else if (sample_read(model, &model_vtable, 8)) {
                if (model_vtable == X4P(0x2c4f480)) {
                    n += snprintf(out + n, sizeof(out) - (size_t)n, ";steering=spline:%llu",
                                  (unsigned long long)generation);
                }
                /* U::Path::LinearFlightControlModel: an NPC switches to it in some flight states. */
                else if (model_vtable == X4P(0x2c4f610)) {
                    n += snprintf(out + n, sizeof(out) - (size_t)n, ";steering=linear:%llu",
                                  (unsigned long long)generation);
                } else if (slot_controller) {
                    n += snprintf(out + n, sizeof(out) - (size_t)n, ";steering=slot:%llu:%llx",
                                  (unsigned long long)generation,
                                  (unsigned long long)(X4R((unsigned char *)model_vtable)));
                } else {
                    n += snprintf(out + n, sizeof(out) - (size_t)n, ";steering=unsupported:%llx",
                                  (unsigned long long)(X4R((unsigned char *)model_vtable)));
                }
            } else {
                return actor_unavailable(L, "steering_type_read", NULL);
            }
        }
    }
    if (spline_installed) {
        void *model, *model_vtable;
        uint32_t values[4];
        if (!slots || !sample_read(slots - 0xad0 + 0xf10, &model, 8)) {
            return actor_unavailable(L, "spline_model_read", NULL);
        }
        if (model && !sample_read(model, &model_vtable, 8)) {
            return actor_unavailable(L, "spline_type_read", NULL);
        }
        if (model && model_vtable == X4P(SPLINE_ENTRY) - 0x70) {
            if (!spline_state(model, slots - 0xad0, values)) {
                return actor_unavailable(L, "spline_state", model_vtable);
            }
            n += snprintf(out + n, sizeof(out) - (size_t)n, ";spline_state=%08x%08x%08x%08x", values[0],
                          values[1], values[2], values[3]);
        } else {
            n += snprintf(out + n, sizeof(out) - (size_t)n, ";spline_state=none");
        }
    }
    if (agent_installed && actor_number_is_ship(actor) &&
        agent_identity((unsigned)actor - 1, slots - 0xad0)) {
        unsigned char *agent = slots - 0xad0;
        uint32_t limits[24];
        uint64_t stamp;
        for (unsigned j = 0; j < 3; j++) {
            unsigned offset = j * 0x1a0;
            if (!sample_read(agent + offset, limits, sizeof(limits)) ||
                !sample_read(agent + offset + 0x178, &stamp, 8)) {
                break;
            }
            n += snprintf(out + n, sizeof(out) - (size_t)n, ";limits%u=", j);
            n += hex_words(out + n, sizeof(out) - (size_t)n, limits, 24);
            n += snprintf(out + n, sizeof(out) - (size_t)n, ";stamp%u=%016llx", j, (unsigned long long)stamp);
        }
        unsigned char *role, *posts, *pilot, *controlled, skill_byte;
        uint64_t role_index;
        void *controlled_ship, *pilot_vtable;
        if (sample_read(X4P(0x38f4d00), &role, 8) && sample_read(role + 0x1b0, &role_index, 8) &&
            role_index < 64 && sample_read(object + 0x418, &posts, 8) &&
            sample_read(posts + role_index * 16 + 8, &pilot, 8) &&
            sample_read(pilot + 0x308, &controlled, 8) &&
            sample_read(controlled + role_index * 8, &controlled_ship, 8) && controlled_ship == object &&
            sample_read(pilot + 0x3d6, &skill_byte, 1) && sample_read(pilot, &pilot_vtable, 8)) {
            n += snprintf(out + n, sizeof(out) - (size_t)n,
                          ";pilot_piloting=%u;pilot_packed=%02x;pilot_vtable=%llx", skill_byte >> 4,
                          skill_byte, (unsigned long long)(X4R((unsigned char *)pilot_vtable)));
        }
    }
    /* References, flags and padding: never in the portable digest; tells late waypoints from drift. */
    uint64_t refresh_time;
    unsigned refresh_index;
    if (!sample_read(controller + 0xc0, &refresh_time, 8) ||
        !sample_read(controller + 0xc8, &refresh_index, 4)) {
        return actor_unavailable(L, "navigation_refresh", NULL);
    }
    n += snprintf(out + n, sizeof(out) - (size_t)n, ";nav_refresh=%016llx:%u",
                  (unsigned long long)refresh_time, refresh_index);
    for (unsigned j = 0; j < 2; j++) {
        uint32_t tail[0x140 / 4];
        if (!sample_read(slots + (j ? 1 - index : index) * 0x1a0 + 0x60, tail, sizeof(tail))) {
            return actor_unavailable(L, "state_tail", NULL);
        }
        n += snprintf(out + n, sizeof(out) - (size_t)n, ";nav_tail%u=", j);
        n += hex_words(out + n, sizeof(out) - (size_t)n, tail, 0x140 / 4);
    }
    p_lua_pushlstring(L, out, (size_t)n);
    return 1;
}
#endif
