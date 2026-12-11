/* NPC finish, Lua functions: gate.npc_finish(0) answers how many NPC_FINISH rows wait, npc_finish(n) reads
 * row n and npc_finish_clear() empties them (UI thread).
 * Module: determinism/scripts/npc/npc_finish.h. */

#ifndef X4MP_RUST_NPC_SPEAK /* a part of npc_speak: C only (Rust: npc_speak/rust_lua.h) */
static int lua_npc_finish(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 0 || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    if (ordinal == 0) {
        p_lua_pushnumber(L, npc_finish_count);
        return 1;
    }
    if (ordinal > npc_finish_count) {
        p_lua_pushnil(L);
        return 1;
    }
    npc_finish_sample *s = &npc_finishes[(unsigned)ordinal - 1];
    char out[1024];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "ordinal", s->ordinal);
    status_u64(&row, "enqueue", s->enqueue);
    status_u64(&row, "origin", s->origin);
    status_hex64(&row, "saved", s->saved);
    status_hex_u64(&row, "caller", s->caller);
    status_uint(&row, "interrupted", s->interrupted);
    status_uint(&row, "audio", s->audio);
    status_uint(&row, "state", s->state.state);
    status_hex(&row, "handle", s->state.handle);
    status_uint(&row, "page", s->state.page);
    status_uint(&row, "line", s->state.line);
    status_hex64(&row, "duration", s->state.duration);
    status_hex64(&row, "start", s->state.start);
    status_hex64(&row, "clock", s->clock);
    status_key(&row, "flags");
    status_append_uint(&row, s->flags[0]);
    status_append_text(&row, "/");
    status_append_uint(&row, s->flags[1]);
    status_append_text(&row, "/");
    status_append_uint(&row, s->flags[2]);
    status_key(&row, "rng");
    status_append_hex64(&row, s->before);
    status_append_text(&row, "/");
    status_append_hex64(&row, s->after);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
static int lua_npc_finish_clear(lua_State *L) {
    int ok = GetCurrentThreadId() == ui_thread;
    if (ok) {
        npc_finish_count = 0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
#endif
