/* NPC ready, Lua functions: gate.npc_ready(0) answers how many NPC_READY rows wait, npc_ready(n) reads row n
 * and npc_ready_clear() empties them (UI thread).
 * Module: determinism/scripts/npc/npc_ready.h. */

#ifndef X4MP_RUST_NPC_SPEAK /* a part of npc_speak: C only (Rust: npc_speak/rust_lua.h) */
static int lua_npc_ready(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 0 || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    if (ordinal == 0) {
        p_lua_pushnumber(L, npc_ready_count);
        return 1;
    }
    if (ordinal > npc_ready_count) {
        p_lua_pushnil(L);
        return 1;
    }
    npc_ready_sample *s = &npc_ready_samples[(unsigned)ordinal - 1];
    char out[768];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "ordinal", s->ordinal);
    status_u64(&row, "enqueue", s->enqueue);
    status_u64(&row, "origin", s->origin);
    status_hex64(&row, "saved", s->saved);
    status_u64(&row, "start_event", s->start_event);
    status_u64(&row, "generation", s->generation);
    status_uint(&row, "page", s->page);
    status_uint(&row, "line", s->line);
    status_hex64(&row, "duration", s->duration);
    status_hex64(&row, "estimate", s->estimate);
    status_hex64(&row, "start", s->start);
    status_hex64(&row, "clock", s->clock);
    status_uint(&row, "repeat", s->repeat);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
static int lua_npc_ready_clear(lua_State *L) {
    int ok = GetCurrentThreadId() == ui_thread;
    if (ok) {
        npc_ready_count = 0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
#endif
