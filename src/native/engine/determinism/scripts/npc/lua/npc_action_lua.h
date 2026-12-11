/* NPC action, Lua functions: gate.npc_action_rows() says that something drains the rows
 * (native_gate_npc_lifecycle). gate.npc_action(0) answers how many NPC_ACTION rows wait, npc_action(n) reads
 * row n and npc_action_clear() empties them (UI thread).
 * Module: determinism/scripts/npc/npc_action.h. */

#ifndef X4MP_RUST_NPC_ACTION /* the C Lua methods; Rust: rust_lua.h */
/* ---- Turn on ---- */

static int lua_npc_action_rows(lua_State *L) {
    npc_action_rows = 1;
    p_lua_pushnumber(L, 1);
    return 1;
}

/* ---- Rows ---- */

static int lua_npc_action(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 0 || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    if (ordinal == 0) {
        p_lua_pushnumber(L, npc_action_count);
        return 1;
    }
    if (ordinal > npc_action_count) {
        p_lua_pushnil(L);
        return 1;
    }
    npc_action_sample *record = &npc_actions[(unsigned)ordinal - 1];
    nested_action_sample *s = &record->state;
    char out[1024];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "ordinal", s->ordinal);
    status_u64(&row, "interrupt", s->interrupt);
    status_u64(&row, "step", s->step);
    status_uint(&row, "actor", s->actor);
    status_u64(&row, "parent", s->parent);
    status_uint(&row, "depth", s->depth);
    status_hex(&row, "owner", s->owner);
    status_hex64(&row, "program", s->program);
    status_u64(&row, "pc", s->pc);
    status_u64(&row, "next", s->next);
    status_hex_u64(&row, "type", s->type);
    status_hex_u64(&row, "action", s->action);
    status_uint(&row, "chance", s->chance);
    status_key(&row, "flags");
    status_append_uint(&row, s->flags_before);
    status_append_text(&row, "/");
    status_append_uint(&row, s->flags_after);
    status_key(&row, "rng");
    status_append_hex64(&row, s->before);
    status_append_text(&row, "/");
    status_append_hex64(&row, s->after);
    status_uint(&row, "named", record->named);
    status_text(&row, "cue", record->cue);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
static int lua_npc_action_clear(lua_State *L) {
    int ok = GetCurrentThreadId() == ui_thread;
    if (ok) {
        npc_action_count = 0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/npc/npc_action/rust_check.h"
#endif
#else
#include "determinism/scripts/npc/npc_action/rust_lua.h"
#endif
