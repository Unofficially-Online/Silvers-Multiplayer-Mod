/* Cover slots, Lua surface: gate.cover_slots(), gate.cover_slots_status() and gate.cover_slots_look(k)
 * (players/slots/cover_slots.h). The probe arms the module before the snapshot load and reads this client's
 * slot every tick; the UI replay's scripts read any slot.
 * Turn on: native_gate_cover_slots = true (session default).
 * History: docs/native/history/cover_slots.md */

#ifndef X4MP_RUST_COVER_SLOTS /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (UI thread; nil or 0 on another thread).
 *   gate.cover_slots()           the probe, before the snapshot load and the first frame: 1 armed
 *   gate.cover_slots_status()    the probe at arming, for the watcher and at the stop: the COVER_SLOTS row
 *   gate.cover_slots_look(k)     the probe's frame (this client's slot) and the UI replay's cover_look: slot
 *                                k's cover as the simulation holds it, read only, also with the module off */

/* ---- Arming and status ---- */

static int lua_cover_slots(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && pcov_arm());
    return 1;
}
static int lua_cover_slots_status(lua_State *L) {
    char out[512];
    int n = accept_ui() ? pcov_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- A slot's cover ---- */

static int lua_cover_slots_look(lua_State *L) {
    const double slot = p_lua_tonumber(L, 1);
    char out[320];
    int n = 0;
    if (accept_ui() && isfinite(slot) && slot >= 1 && slot <= PILOT_SLOTS && floor(slot) == slot) {
        n = pcov_look((unsigned)slot, out, sizeof(out));
    }
    if (n > 0 && (size_t)n < sizeof(out)) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/slots/cover_slots/rust_check.h"
#endif
#else
#include "players/slots/cover_slots/rust_lua.h"
#endif
