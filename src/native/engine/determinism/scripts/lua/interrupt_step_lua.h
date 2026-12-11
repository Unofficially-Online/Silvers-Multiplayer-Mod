/* Interrupt step, Lua functions: gate.interrupt_step(0) answers how many INTERRUPT_STEP rows wait,
 * interrupt_step(n) reads row n and interrupt_step_clear() empties them (UI thread).
 * Module: determinism/scripts/interrupt_step.h. */

#ifndef X4MP_RUST_INTERRUPT_STEP /* the C Lua methods; Rust: rust_lua.h */
static int lua_interrupt_step(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 0 || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    if (ordinal == 0) {
        p_lua_pushnumber(L, interrupt_step_count);
        return 1;
    }
    if (ordinal > interrupt_step_count) {
        p_lua_pushnil(L);
        return 1;
    }
    interrupt_step_sample *s = &interrupt_steps[(unsigned)ordinal - 1];
    char out[512];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "ordinal", s->ordinal);
    status_u64(&row, "parent", s->parent);
    status_uint(&row, "actor", s->actor);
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
    status_append_hex64(&row, s->rng_before);
    status_append_text(&row, "/");
    status_append_hex64(&row, s->rng_after);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
static int lua_interrupt_step_clear(lua_State *L) {
    int ok = GetCurrentThreadId() == ui_thread;
    if (ok) {
        interrupt_step_count = 0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/interrupt_step/rust_check.h"
#endif
#else
#include "determinism/scripts/interrupt_step/rust_lua.h"
#endif
