/* NPC trigger, Lua functions: gate.npc_cause(0 | n) and npc_trigger(0 | n) answer how many NPC_CAUSE and
 * NPC_TRIGGER rows wait or read row n (UI thread). npc_trigger_clear() empties them and the NPC_PROVENANCE
 * rows, only outside a traced run.
 * Module: determinism/scripts/npc/npc_trigger.h. */

#ifndef X4MP_RUST_NPC_TRIGGER /* the C Lua methods; Rust: rust_lua.h */
static int lua_npc_cause(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 0 || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    if (ordinal == 0) {
        p_lua_pushnumber(L, npc_cause_count);
        return 1;
    }
    if (ordinal > npc_cause_count) {
        p_lua_pushnil(L);
        return 1;
    }
    npc_cause_sample *s = &npc_causes[(unsigned)ordinal - 1];
    char out[768];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "irq", s->irq);
    status_u64(&row, "actor", s->actor);
    status_hex64(&row, "key", s->key);
    status_u64(&row, "occurrence", s->occurrence);
    status_hex64(&row, "script", s->script);
    status_u64(&row, "pc", s->pc);
    status_key(&row, "range");
    status_append_u64(&row, s->begin);
    status_append_text(&row, "/");
    status_append_u64(&row, s->end);
    status_hex(&row, "event", s->event);
    status_uint(&row, "mode", s->mode);
    status_uint(&row, "status", s->status);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
static int lua_npc_trigger(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 0 || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    if (ordinal == 0) {
        p_lua_pushnumber(L, npc_trigger_count);
        return 1;
    }
    if (ordinal > npc_trigger_count) {
        p_lua_pushnil(L);
        return 1;
    }
    npc_trigger_sample *s = &npc_triggers[(unsigned)ordinal - 1];
    char out[1536];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "ordinal", s->ordinal);
    status_u64(&row, "parent", s->parent);
    status_uint(&row, "depth", s->depth);
    status_uint(&row, "status", s->status);
    status_uint(&row, "legacy", s->legacy);
    status_hex64(&row, "key", s->key);
    status_hex64(&row, "cause", s->cause);
    status_u64(&row, "irq", s->irq);
    status_u64(&row, "step", s->step);
    status_u64(&row, "actor", s->actor);
    status_hex64(&row, "parent_key", s->parent_key);
    status_u64(&row, "visit", s->visit);
    status_u64(&row, "child", s->child);
    status_hex64(&row, "action_program", s->action_program);
    status_u64(&row, "action_pc", s->action_pc);
    status_hex_u64(&row, "type", s->action_type);
    status_hex_u64(&row, "action", s->action);
    status_hex64(&row, "program", s->program);
    status_u64(&row, "pc", s->pc);
    status_hex_u64(&row, "caller", s->caller);
    status_key(&row, "rng");
    status_append_hex64(&row, s->before);
    status_append_text(&row, "/");
    status_append_hex64(&row, s->after);
    status_text(&row, "cue", s->cue);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
static int lua_npc_trigger_clear(lua_State *L) {
    int ok = GetCurrentThreadId() == ui_thread && !npc_trigger_current && !npc_trigger_action_current &&
             !npc_trigger_foreign_depth && !npc_provenance_current && !npc_provenance_overflow_depth;
    if (ok) {
        npc_cause_count = 0;
        npc_trigger_count = 0;
        npc_provenance_count = 0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/npc/npc_trigger/rust_check.h"
#endif
#else
#include "determinism/scripts/npc/npc_trigger/rust_lua.h"
#endif
