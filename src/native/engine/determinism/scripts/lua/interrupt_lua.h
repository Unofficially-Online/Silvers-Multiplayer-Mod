/* Interrupt, Lua functions: gate.interrupt(0) answers how many INTERRUPT rows wait, interrupt(n) reads row n
 * and interrupt_clear() empties them (UI thread).
 * Module: determinism/scripts/interrupt.h. */

#ifndef X4MP_RUST_INTERRUPT /* the C Lua methods; Rust: rust_lua.h */
static int lua_interrupt(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 0 || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    if (ordinal == 0) {
        p_lua_pushnumber(L, interrupt_count);
        return 1;
    }
    if (ordinal > interrupt_count) {
        p_lua_pushnil(L);
        return 1;
    }
    interrupt_sample *e = &interrupt_samples[(unsigned)ordinal - 1];
    char out[640];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", e->tick);
    status_u64(&row, "ordinal", e->ordinal);
    status_uint(&row, "actor", e->actor);
    status_uint(&row, "kind", e->kind);
    status_hex(&row, "event", e->event);
    status_key(&row, "flags");
    status_append_hex(&row, e->flags_before);
    status_append_text(&row, "/");
    status_append_hex(&row, e->flags_after);
    status_text(&row, "script", e->script);
    status_u64(&row, "pc", e->pc);
    status_key(&row, "range");
    status_append_u64(&row, e->begin);
    status_append_text(&row, "/");
    status_append_u64(&row, e->end);
    status_uint(&row, "mode", e->mode);
    status_key(&row, "rng");
    status_append_hex64(&row, e->rng_before);
    status_append_text(&row, "/");
    status_append_hex64(&row, e->rng_after);
    status_key(&row, "values");
    status_append_hex(&row, e->types[0]);
    status_append_text(&row, ":");
    status_append_hex64(&row, e->values[0]);
    status_append_text(&row, ",");
    status_append_hex(&row, e->types[1]);
    status_append_text(&row, ":");
    status_append_hex64(&row, e->values[1]);
    status_hex_u64(&row, "result", e->result);
    p_lua_pushlstring(L, out, strlen(out));
    return 1;
}
static int lua_interrupt_clear(lua_State *L) {
    int ok = GetCurrentThreadId() == ui_thread;
    if (ok) {
        interrupt_count = 0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/interrupt/rust_check.h"
#endif
#else
#include "determinism/scripts/interrupt/rust_lua.h"
#endif
