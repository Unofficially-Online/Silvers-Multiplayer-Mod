/* Nav cadence (Lua): gate.nav_cadence, gate.nav_cadence_watch, gate.nav_probe_init, gate.nav_params_init,
 * gate.nav_cadence_row and gate.nav_cadence_status (determinism/navigation/nav_cadence.h).
 * The probe (tools/dev/native_gate_probe.lua) calls them on the UI thread. core/gate.c includes this file
 * where these functions stood in the unit.
 * History: docs/native/history/nav_cadence.md */

#ifndef X4MP_RUST_NAV_CADENCE /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* gate.nav_cadence(mode): 'far', 'every' or 'observe', before the first frame; 1 armed. */
static int lua_nav_cadence(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    int m = mode && length == 3 && !memcmp(mode, "far", 3)       ? NAV_CADENCE_FAR
            : mode && length == 5 && !memcmp(mode, "every", 5)   ? NAV_CADENCE_EVERY
            : mode && length == 7 && !memcmp(mode, "observe", 7) ? NAV_CADENCE_OBSERVE
                                                                 : NAV_CADENCE_OFF;
    p_lua_pushnumber(L, m != NAV_CADENCE_OFF && nav_cadence_arm(m));
    return 1;
}

/* ---- Rows ---- */

/* gate.nav_cadence_row(index): the NAV_CADENCE_ROW of that index, or nil. */
static int lua_nav_cadence_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[256];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = nav_cadence_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* gate.nav_cadence_watch(saved): one more watched ship, its saved ID as 16 lowercase hex digits; 1 added. */
static int lua_nav_cadence_watch(lua_State *L) {
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 1, &length);
    uint64_t saved = 0;
    int ok = text && length == 16;
    for (size_t i = 0; ok && i < 16; i++) {
        char ch = text[i];
        unsigned v = ch >= '0' && ch <= '9'   ? (unsigned)(ch - '0')
                     : ch >= 'a' && ch <= 'f' ? (unsigned)(ch - 'a' + 10)
                                              : 16u;
        if (v > 15) {
            ok = 0;
        } else {
            saved = (saved << 4) | v;
        }
    }
    p_lua_pushnumber(L, ok && nav_cadence_watch_add(saved));
    return 1;
}

/* ---- Loaded deadlines ---- */

/* gate.nav_probe_init(): the obstacle-probe deadlines a save loaded with are due now; after nav_cadence. */
static int lua_nav_probe_init(lua_State *L) {
    p_lua_pushnumber(L, nav_probe_arm());
    return 1;
}
/* gate.nav_params_init(): the parameter refresh deadlines a save loaded with are due now; after it. */
static int lua_nav_params_init(lua_State *L) {
    p_lua_pushnumber(L, nav_params_arm());
    return 1;
}

/* ---- Status ---- */

/* gate.nav_cadence_status(): the NAV_CADENCE row, or nil. */
static int lua_nav_cadence_status(lua_State *L) {
    char out[6144];
    out[0] = 0;
    int n = srow_done("nav_cadence_status", out, sizeof(out),
                      accept_ui() ? nav_cadence_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/navigation/nav_cadence/rust_check.h"
#endif
#else
#include "determinism/navigation/nav_cadence/rust_lua.h"
#endif
