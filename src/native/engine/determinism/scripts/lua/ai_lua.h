/* AI, Lua functions: gate.ai(actor) reads the last AI script run sampled for a fixture actor's ship.
 * Module: determinism/scripts/ai.h. */

#ifndef X4MP_RUST_AI /* the C Lua methods; Rust: rust_lua.h */
static int lua_ai(lua_State *L) {
    double actor = p_lua_tonumber(L, 1);
    if (!ai_installed || GetCurrentThreadId() != ui_thread || !actor_number_is_ship(actor)) {
        p_lua_pushnil(L);
        return 1;
    }
    ai_sample *s = &ai_samples[(unsigned)actor - 1];
    char out[512];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "calls", s->calls);
    status_text(&row, "script", s->script);
    status_u64(&row, "pc", s->pc_before);
    status_u64(&row, "next", s->pc_after);
    status_hex64(&row, "rng_before", s->rng_before);
    status_hex64(&row, "rng_after", s->rng_after);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/ai/rust_check.h"
#endif
#else
#include "determinism/scripts/ai/rust_lua.h"
#endif
