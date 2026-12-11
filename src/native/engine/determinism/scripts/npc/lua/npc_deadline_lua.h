/* NPC deadline, Lua functions: gate.speech_time() arms the speech time; speech_time_status() and
 * speech_time_row(index) read it. npc_deadline(0 | n) and npc_deadline_clear() are the experiment's rows (UI
 * thread).
 * Module: determinism/scripts/npc/npc_deadline.h. */

/* ---- Experiment rows ---- */

#ifndef X4MP_RUST_NPC_SPEAK /* a part of npc_speak: C only (Rust: npc_speak/rust_lua.h) */
static int lua_npc_deadline(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 0 || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    if (ordinal == 0) {
        p_lua_pushnumber(L, npc_deadline_count);
        return 1;
    }
    if (ordinal > npc_deadline_count) {
        p_lua_pushnil(L);
        return 1;
    }
    npc_deadline_sample *s = &npc_deadlines[(unsigned)ordinal - 1];
    char out[768];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "ordinal", s->ordinal);
    status_u64(&row, "enqueue", s->enqueue);
    status_u64(&row, "origin", s->origin);
    status_hex64(&row, "saved", s->saved);
    status_uint(&row, "page", s->page);
    status_uint(&row, "line", s->line);
    status_hex64(&row, "duration", s->duration);
    status_hex64(&row, "start", s->start);
    status_hex64(&row, "clock", s->clock);
    status_uint(&row, "early", s->early);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
static int lua_npc_deadline_clear(lua_State *L) {
    int ok = GetCurrentThreadId() == ui_thread;
    if (ok) {
        npc_deadline_count = 0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- Speech time ---- */

static int lua_speech_time(lua_State *L) {
    p_lua_pushnumber(L, speech_time_arm());
    return 1;
}
static int lua_speech_time_status(lua_State *L) {
    char out[384];
    int n = accept_ui() ? speech_time_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_speech_time_row(lua_State *L) {
    uint64_t index;
    char out[384];
    int n = accept_ui() && lua_index_arg(L, 1, &index) ? speech_time_row_text(index, out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#endif
