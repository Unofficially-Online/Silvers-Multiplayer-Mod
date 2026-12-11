/* Agent update (Lua): gate.agent (determinism/navigation/agent.h).
 * The probe (tools/dev/native_gate_probe.lua) calls it on the UI thread every traced tick, with
 * native_gate_agent_diag. core/gate.c includes this file where the function stood in the unit.
 * History: docs/native/history/agent.md */

#ifndef X4MP_RUST_AGENT /* the C Lua methods; Rust: rust_lua.h */
/* ---- Fixture rows (diagnostic) ---- */

/* gate.agent(actor): fixture ship actor's last Agent update, the AGENT row; nil when not installed. */
static int lua_agent(lua_State *L) {
    double actor = p_lua_tonumber(L, 1);
    if (!agent_installed || GetCurrentThreadId() != ui_thread || !actor_number_is_ship(actor)) {
        p_lua_pushnil(L);
        return 1;
    }
    agent_sample *s = &agent_samples[(unsigned)actor - 1];
    char out[1024];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "calls", s->calls);
    status_u64(&row, "cheap", s->cheap);
    status_u64(&row, "applied_cheap", s->applied_cheap);
    status_hex_digits(&row, "dt", s->dt, 8);
    status_hex64(&row, "time", s->time);
    status_hex64(&row, "rng_before", s->rng_before);
    status_hex64(&row, "rng_after", s->rng_after);
    status_hex64(&row, "tls_time", s->tls_time);
    status_uint(&row, "tls_view", s->tls_view);
    status_key(&row, "before");
    for (unsigned i = 0; i < 24; i++) {
        status_append_hex_digits(&row, s->limits_before[i], 8);
    }
    status_key(&row, "after");
    for (unsigned i = 0; i < 24; i++) {
        status_append_hex_digits(&row, s->limits_after[i], 8);
    }
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/navigation/agent/rust_check.h"
#endif
#else
#include "determinism/navigation/agent/rust_lua.h"
#endif
