/* NPC pilot, Lua functions: gate.npc_pilot_watch(saved) picks the pilot before the load (NPC_PILOT_SAVED
 * only). gate.npc_pilot(0) answers how many NPC_PILOT rows wait, npc_pilot(n) reads row n and
 * npc_pilot_clear() empties them (UI thread).
 * Module: determinism/scripts/npc/npc_pilot.h. */

#ifndef X4MP_RUST_NPC_PILOT /* the C Lua methods; Rust: rust_lua.h */
/* ---- Turn on ---- */

static int lua_npc_pilot_watch(lua_State *L) {
    double saved = p_lua_tonumber(L, 1);
    int ok = saved == (double)NPC_PILOT_SAVED && npc_pilot_configure(NPC_PILOT_SAVED);
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- Rows ---- */

/* A pilot sample's row: the call, its program counter, flags, RNG and result, then its parent and IRQ origin. */
static void npc_pilot_status(status_row *row, const npc_pilot_sample *s) {
    status_u64(row, "tick", s->tick);
    status_u64(row, "ordinal", s->ordinal);
    status_u64(row, "end_tick", s->end_tick);
    status_uint(row, "kind", s->kind);
    status_u64(row, "nest", s->nest);
    status_uint(row, "depth", s->depth);
    status_u64(row, "enter", s->enter);
    status_u64(row, "exit", s->exit);
    status_u64(row, "context", s->context);
    status_hex64(row, "saved", NPC_PILOT_SAVED);
    status_text(row, "script", s->script);
    status_text(row, "after_script", s->script_after);
    status_key(row, "pc");
    status_append_u64(row, s->pc_before);
    status_append_text(row, "/");
    status_append_u64(row, s->pc_after);
    status_text(row, "pc_role", s->kind == 3 ? "stored_context" : "execution");
    status_key(row, "flags");
    status_append_hex(row, s->flags_before);
    status_append_text(row, "/");
    status_append_hex(row, s->flags_after);
    status_hex(row, "event", s->event);
    status_text(row, "event_role", "stored_context");
    status_key(row, "types");
    status_append_hex(row, s->types[0]);
    status_append_text(row, "/");
    status_append_hex(row, s->types[1]);
    status_text(row, "payloads", "opaque");
    status_uint(row, "mode", s->mode);
    status_key(row, "range");
    status_append_u64(row, s->begin);
    status_append_text(row, "/");
    status_append_u64(row, s->end);
    status_key(row, "rng");
    status_append_hex64(row, s->rng_before);
    status_append_text(row, "/");
    status_append_hex64(row, s->rng_after);
    status_uint(row, "returned", s->returned);
    status_uint(row, "after_status", s->after_status);
    status_uint(row, "errors", s->errors);
    status_uint(row, "parent_kind", s->parent_kind);
    status_uint(row, "parent_status", s->parent_status);
    status_uint(row, "parent_self", s->parent_self);
    status_hex64(row, "parent_saved", s->parent_saved);
    status_text(row, "parent_name", s->parent_name);
    status_u64(row, "parent_pc", s->parent_pc);
    status_hex_u64(row, "parent_caller", s->parent_caller);
    status_uint(row, "parent_caller_source", s->parent_caller_source);
    status_hex_u64(row, "irq_caller_raw", s->irq_origin.raw);
    status_hex_u64(row, "irq_caller", s->irq_origin.caller);
    status_uint(row, "irq_caller_source", s->irq_origin.source);
}
static int lua_npc_pilot(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 0 || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    if (ordinal == 0) {
        p_lua_pushnumber(L, npc_pilot_count);
        return 1;
    }
    if (ordinal > npc_pilot_count) {
        p_lua_pushnil(L);
        return 1;
    }
    /* The longest row (version 2: integer maxima, bounded names) takes 1734 bytes with its NUL. */
    npc_pilot_sample *s = &npc_pilots[(unsigned)ordinal - 1];
    char out[2048];
    status_row row = status_begin(out, sizeof(out));
    npc_pilot_status(&row, s);
    if (!status_fits(&row)) {
        npc_pilot_failure();
        p_lua_pushnil(L);
        return 1;
    }
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
static int lua_npc_pilot_clear(lua_State *L) {
    p_lua_pushnumber(L, npc_pilot_clear());
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/npc/npc_pilot/rust_check.h"
#endif
#else
#include "determinism/scripts/npc/npc_pilot/rust_lua.h"
#endif
