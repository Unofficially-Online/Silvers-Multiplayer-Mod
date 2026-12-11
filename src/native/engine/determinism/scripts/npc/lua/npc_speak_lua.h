/* NPC speak, Lua functions: gate.npc_speak(0) answers how many NPC_SPEAK rows wait, npc_speak(n) reads row n
 * and npc_speak_clear() empties them (UI thread).
 * Module: determinism/scripts/npc/npc_speak.h. */

#ifndef X4MP_RUST_NPC_SPEAK /* the C Lua methods; Rust: rust_lua.h */
static int lua_npc_speak(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 0 || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    if (ordinal == 0) {
        p_lua_pushnumber(L, npc_speak_count);
        return 1;
    }
    if (ordinal > npc_speak_count) {
        p_lua_pushnil(L);
        return 1;
    }
    npc_speak_sample *s = &npc_speaks[(unsigned)ordinal - 1];
    char out[1024];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "ordinal", s->ordinal);
    status_u64(&row, "action", s->action);
    status_u64(&row, "exec", s->exec);
    status_hex64(&row, "saved", s->saved);
    status_hex64(&row, "entity", s->entity);
    status_hex_u64(&row, "caller", s->caller);
    status_hex64(&row, "clock", s->clock);
    status_key(&row, "state");
    status_append_uint(&row, s->a.state);
    status_append_text(&row, "/");
    status_append_uint(&row, s->b.state);
    status_key(&row, "handle");
    status_append_hex(&row, s->a.handle);
    status_append_text(&row, "/");
    status_append_hex(&row, s->b.handle);
    status_key(&row, "page");
    status_append_uint(&row, s->a.page);
    status_append_text(&row, "/");
    status_append_uint(&row, s->b.page);
    status_key(&row, "line");
    status_append_uint(&row, s->a.line);
    status_append_text(&row, "/");
    status_append_uint(&row, s->b.line);
    status_key(&row, "duration");
    status_append_hex64(&row, s->a.duration);
    status_append_text(&row, "/");
    status_append_hex64(&row, s->b.duration);
    status_key(&row, "start");
    status_append_hex64(&row, s->a.start);
    status_append_text(&row, "/");
    status_append_hex64(&row, s->b.start);
    status_key(&row, "rng");
    status_append_hex64(&row, s->before);
    status_append_text(&row, "/");
    status_append_hex64(&row, s->after);
    status_u64(&row, "enqueue", s->enqueue);
    status_u64(&row, "origin", s->origin);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
static int lua_npc_speak_clear(lua_State *L) {
    int ok = GetCurrentThreadId() == ui_thread;
    if (ok) {
        npc_speak_count = 0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/npc/npc_speak/rust_check.h"
#endif
#else
#include "determinism/scripts/npc/npc_speak/rust_lua.h"
#endif
