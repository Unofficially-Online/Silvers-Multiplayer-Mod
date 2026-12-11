/* NPC RNG, Lua functions: the experiment's rows. gate.npc_exec(0) answers how many NPC_EXEC rows wait,
 * npc_exec(n) reads row n and npc_exec_clear() empties them (UI thread).
 * Module: determinism/scripts/npc/npc_rng.h. */

#ifndef X4MP_RUST_NPC_RNG /* the C Lua methods; Rust: rust_lua.h */
static int lua_npc_exec(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 0 || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    if (ordinal == 0) {
        p_lua_pushnumber(L, npc_exec_count);
        return 1;
    }
    if (ordinal > npc_exec_count) {
        p_lua_pushnil(L);
        return 1;
    }
    npc_exec_sample *s = &npc_exec_samples[(unsigned)ordinal - 1];
    char out[1024];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "ordinal", s->ordinal);
    status_u64(&row, "parent", s->parent);
    status_uint(&row, "depth", s->depth);
    status_hex64(&row, "key", s->key);
    status_u64(&row, "call", s->call);
    status_hex64(&row, "program", s->program);
    status_u64(&row, "pc", s->pc);
    status_hex64(&row, "before", s->before);
    status_hex64(&row, "scoped", s->scoped);
    status_hex64(&row, "after", s->after);
    status_hex64(&row, "restored", s->restored);
    status_text(&row, "cue", s->cue);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
static int lua_npc_exec_clear(lua_State *L) {
    int ok = GetCurrentThreadId() == ui_thread;
    if (ok) {
        npc_exec_count = 0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/npc/npc_rng/rust_check.h"
#endif
#else
#include "determinism/scripts/npc/npc_rng/rust_lua.h"
#endif
