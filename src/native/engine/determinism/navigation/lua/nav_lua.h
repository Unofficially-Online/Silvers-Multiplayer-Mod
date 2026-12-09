/* Navigation upkeep (Lua): gate.nav (determinism/navigation/nav.h).
 * The probe (tools/dev/native_gate_probe.lua) calls it on the UI thread every traced tick, with
 * native_gate_nav_diag. core/gate.c includes this file where the function stood in the unit.
 * History: docs/native/history/nav.md */

#ifndef X4MP_RUST_NAV /* the C Lua methods; Rust: rust_lua.h */
/* ---- Fixture rows (diagnostic) ---- */

/* gate.nav(actor): fixture ship actor's last navigation upkeep, the NAV row; nil when not installed. */
static int lua_nav(lua_State *L) {
    double actor = p_lua_tonumber(L, 1);
    if (!nav_installed || GetCurrentThreadId() != ui_thread || !actor_number_is_ship(actor)) {
        p_lua_pushnil(L);
        return 1;
    }
    nav_sample *s = &nav_samples[(unsigned)actor - 1];
    char out[512];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "calls", s->calls);
    status_hex64(&row, "time", s->time);
    status_hex64(&row, "deadline_before", s->deadline_before);
    status_hex64(&row, "deadline_after", s->deadline_after);
    status_uint(&row, "initialized", s->initialized);
    status_hex64(&row, "rng_before", s->rng_before);
    status_hex64(&row, "rng_after", s->rng_after);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/navigation/nav/rust_check.h"
#endif
#else
#include "determinism/navigation/nav/rust_lua.h"
#endif
