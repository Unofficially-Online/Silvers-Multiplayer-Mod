/* Registry fixture (Lua): the construction fixture's gate.ship_reserve, ship_bind, ship_status and
 * ship_raw_motion.
 * Module: determinism/creation/registry_fixture.h. core/gate.c includes this file where they stood.
 * History: docs/native/history/registry.md */

/* A refusal stops the gate (75) and answers nil and the reason with the stage and the identity note. */
static int registry_refuse(lua_State *L, const char *why) {
    char out[2304];
    int n = snprintf(out, sizeof(out), "registry=%s stage=%s%s", why, registry_stage, registry_identity_note);
    InterlockedIncrement64(&registry_failures);
    finish(75);
    p_lua_pushnil(L);
    p_lua_pushlstring(L, out, (size_t)n);
    return 2;
}
/* ship_reserve(handle, macro, owner, tick): the actor slot reserved for a new ship. */
static int lua_ship_reserve(lua_State *L) {
    size_t hl = 0, ml = 0, ol = 0;
    const char *h = p_lua_tolstring(L, 1, &hl), *macro = p_lua_tolstring(L, 2, &ml),
               *owner = p_lua_tolstring(L, 3, &ol);
    double tick = p_lua_tonumber(L, 4);
    uint64_t handle;
    registry_stage = "reservation";
    registry_identity_note[0] = 0;
    if (!registry_enabled() || registry_failures || !registry_handle(h, hl, &handle) || !isfinite(tick) ||
        tick < 1 || tick > 2147483647 || floor(tick) != tick ||
        (tick != (double)stats.issued && !registry_find(handle)) || !registry_pins()) {
        return registry_refuse(L, "reservation_guard");
    }
    unsigned actor = registry_reserve(handle, macro, ml, owner, ol, (uint64_t)tick);
    if (!actor) {
        return registry_refuse(L, "reservation_record");
    }
    p_lua_pushnumber(L, actor);
    return 1;
}
/* ship_bind(handle, runtime ID): the reserved slot bound to the live ship; 1 and the identity evidence. */
static int lua_ship_bind(lua_State *L) {
    size_t hl = 0, rl = 0;
    const char *h = p_lua_tolstring(L, 1, &hl), *r = p_lua_tolstring(L, 2, &rl);
    uint64_t handle, runtime;
    registry_stage = "bind_guard";
    registry_identity_note[0] = 0;
    if (!registry_enabled() || !creation_bind_arguments(h, hl, r, rl, &handle, &runtime)) {
        return registry_refuse(L, "bind_guard");
    }
    unsigned actor = registry_find(handle);
    void *map = *(void **)(X4P(0x6cf1500));
    if (!actor || !registry_bind(actor, runtime, (snapshot_find_fn)(X4P(0xced70)), map)) {
        return registry_refuse(L, "bind");
    }
    registry_describe_identity(actor_components[actor - 1], runtime);
    char evidence[2560];
    int n = snprintf(
            evidence, sizeof(evidence),
            "SHIP_BIND_IDENTITY_1 pinset=small_xl_v1 move_pin=7cc810/1503/a0346a6203409b640354b5bef3df9521b06d53da40fd23a1c701e562a863ec8b"
            " death_pin=7cd610/180/acf5deebe3cd68de95084938ccf71d601f4c5f1d1f18b2ecf4826ee85d43a99e%s",
            registry_identity_note);
    p_lua_pushnumber(L, 1);
    p_lua_pushlstring(L, evidence, (size_t)n);
    return 2;
}
/* ship_status(handle): the SHIP_REGISTRY_1 row; a bound ship's identity is checked again first. */
static int lua_ship_status(lua_State *L) {
    size_t hl = 0;
    const char *h = p_lua_tolstring(L, 1, &hl);
    uint64_t handle;
    registry_stage = "status";
    registry_identity_note[0] = 0;
    if (!registry_enabled() || registry_failures || !registry_handle(h, hl, &handle)) {
        return registry_refuse(L, "status_guard");
    }
    unsigned actor = registry_find(handle);
    if (!actor) {
        return registry_refuse(L, "unknown_handle");
    }
    dynamic_ship *s = &dynamic_ships[actor - ACTOR_DYNAMIC_FIRST];
    unsigned identity = 0;
    if (s->bound_tick) {
        void *object;
        unsigned char *slots;
        identity = registry_native_ship(actor, actor_ids[actor - 1], (snapshot_find_fn)(X4P(0xced70)),
                                        *(void **)(X4P(0x6cf1500)), &object, &slots) &&
                   object == actor_components[actor - 1] && s->prepared_tick && !s->late_updates;
        if (!identity) {
            return registry_refuse(L, "lifetime");
        }
    }
    char out[512];
    status_row row = status_begin(out, sizeof(out));
    status_word(&row, "SHIP_REGISTRY_1");
    status_separator(&row, ";");
    status_hex64(&row, "handle", handle);
    status_uint(&row, "slot", actor);
    status_u64(&row, "reserved_tick", s->reserved_tick);
    status_u64(&row, "bound_tick", s->bound_tick);
    status_u64(&row, "prepared_tick", s->prepared_tick);
    status_u64(&row, "first_update_tick", s->first_update_tick);
    status_uint(&row, "first_update_kind", s->first_update_kind);
    status_uint(&row, "late_updates", s->late_updates);
    status_uint(&row, "identity_ok", identity);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
/* ship_raw_motion(handle, runtime ID): the SHIP_RAW_MOTION_1 row and its local detail. */
static int lua_ship_raw_motion(lua_State *L) {
    size_t hl = 0, rl = 0;
    const char *h = p_lua_tolstring(L, 1, &hl), *r = p_lua_tolstring(L, 2, &rl);
    uint64_t handle, runtime;
    registry_stage = "raw_motion_guard";
    registry_identity_note[0] = 0;
    if (!registry_enabled() || registry_failures || !registry_handle(h, hl, &handle) ||
        !registry_runtime_text(r, rl, &runtime)) {
        return registry_refuse(L, "raw_motion_guard");
    }
    unsigned actor = registry_find(handle);
    void *map = NULL;
    char out[1536], detail[256];
    const char *why = "map";
    if (!actor || !read_local(X4P(0x6cf1500), &map, 8) || !map ||
        !registry_raw_motion(actor, runtime, (snapshot_find_fn)(X4P(0xced70)), map, read_local, out,
                             sizeof(out), detail, sizeof(detail), &why)) {
        registry_stage = why;
        return registry_refuse(L, "raw_motion");
    }
    p_lua_pushlstring(L, out, strlen(out));
    p_lua_pushlstring(L, detail, strlen(detail));
    return 2;
}
