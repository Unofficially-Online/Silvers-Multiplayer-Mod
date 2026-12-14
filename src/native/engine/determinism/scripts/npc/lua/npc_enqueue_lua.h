/* NPC enqueue, Lua functions: gate.npc_enqueue(0) answers how many NPC_ENQUEUE rows wait, npc_enqueue(n)
 * reads row n and npc_enqueue_clear() empties them (UI thread).
 * Module: determinism/scripts/npc/npc_enqueue.h. */

#ifndef X4MP_RUST_NPC_SPEAK /* a part of npc_speak: C only (Rust: npc_speak/rust_lua.h) */
static int lua_npc_enqueue(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 0 || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    if (ordinal == 0) {
        p_lua_pushnumber(L, npc_enqueue_count);
        return 1;
    }
    if (ordinal > npc_enqueue_count) {
        p_lua_pushnil(L);
        return 1;
    }
    npc_enqueue_sample *s = &npc_enqueues[(unsigned)ordinal - 1];
    char out[2048];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "ordinal", s->ordinal);
    status_u64(&row, "action", s->action);
    status_u64(&row, "exec", s->exec);
    status_hex64(&row, "saved", s->saved);
    status_int(&row, "priority", s->priority);
    status_uint(&row, "interrupt", s->interrupt);
    status_key(&row, "recipients");
    status_append_hex64(&row, s->recipients[0]);
    status_append_text(&row, "/");
    status_append_hex64(&row, s->recipients[1]);
    status_hex(&row, "flags", s->flags);
    status_uint(&row, "count", s->count);
    status_uint(&row, "result", s->result);
    status_key(&row, "rng");
    status_append_hex64(&row, s->before);
    status_append_text(&row, "/");
    status_append_hex64(&row, s->after);
    status_key(&row, "lines");
    if (!s->count) {
        status_append_text(&row, "-");
    }
    for (unsigned i = 0; i < s->count; i++) {
        status_append_text(&row, i ? "," : "");
        status_append_hex_digits(&row, s->lines[i][0], 8);
        status_append_text(&row, "/");
        status_append_hex_digits(&row, s->lines[i][1], 8);
    }
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
static int lua_npc_enqueue_clear(lua_State *L) {
    int ok = GetCurrentThreadId() == ui_thread;
    if (ok) {
        npc_enqueue_count = 0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
#endif
