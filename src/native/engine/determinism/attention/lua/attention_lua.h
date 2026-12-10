/* Attention timer (Lua): gate.attention_all, gate.attention_all_status and gate.attention.
 * Module: determinism/attention/attention.h. core/gate.c includes this file where they stood.
 * History: docs/native/history/attention.md */

#ifndef X4MP_RUST_ATTENTION /* the C Lua methods; Rust: rust_lua.h */
/* Before the first admitted frame: every object with a portable key refreshes on the same ticks. */
static int lua_attention_all(lua_State *L) {
    p_lua_pushnumber(L, attention_all_arm());
    return 1;
}
static int lua_attention_all_status(lua_State *L) {
    char out[512];
    out[0] = 0;
    int n = srow_done("attention_all_status", out, sizeof(out),
                      accept_ui() ? attention_all_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* gate.attention(actor): a fixture ship actor's last refresh sample, UI thread only; nil otherwise. */
static int lua_attention(lua_State *L) {
    double actor = p_lua_tonumber(L, 1);
    if (!attention_installed || GetCurrentThreadId() != ui_thread || !isfinite(actor) ||
        !actor_number_is_ship(actor)) {
        p_lua_pushnil(L);
        return 1;
    }
    attention_sample *s = &attention_samples[(unsigned)actor - 1];
    char out[384];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "calls", s->calls);
    status_hex64(&row, "time", s->time);
    status_uint(&row, "level_before", s->level_before);
    status_uint(&row, "level_after", s->level_after);
    status_hex64(&row, "due_before", s->due_before);
    status_hex64(&row, "due_after", s->due_after);
    status_uint(&row, "initialized", s->initialized);
    status_hex64(&row, "rng_before", s->before);
    status_hex64(&row, "rng_after", s->after);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/attention/attention/rust_check.h"
#endif
#else
#include "determinism/attention/attention/rust_lua.h"
#endif
