/* Anim clock, Lua surface: the probe arms the clock (presentation/render/anim_clock.h) and reads its rows.
 * gate.anim_clock(rule) arms it before the snapshot load; _present and _rest add the two rules on by default.
 * Turn on: native_gate_anim_clock = 'events', with _present and _rest (on in every session).
 * History: docs/native/history/anim_clock.md */

#ifndef X4MP_RUST_ANIM_CLOCK /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (all from tools/dev/native_gate_probe.lua, UI thread).
 *   lua_anim_clock([rule])        before the snapshot load: 'events', 'next', 'ends' or 'any' (nil); 1 armed
 *   lua_anim_clock_present(1|0)   the render pass inside a presentation scope counts as drawn; 1 when set
 *   lua_anim_clock_rest(1|0)      a sequence at rest is answered at once; 1 when set
 *   lua_anim_clock_status()       the ANIM_CLOCK row (tick log) and ANIM_CLOCK_STOP
 *   lua_anim_clock_hold_row(i)    held sample i (ANIM_CLOCK_HOLD_ROW), nil past the last
 *   lua_anim_clock_def_row(i)     kept definition i of the rule 'events' (ANIM_CLOCK_DEF_ROW), nil past the
 *                                 last */

/* ---- Arming ---- */

static int lua_anim_clock(lua_State *L) {
    size_t n = 0;
    const char *rule = p_lua_tolstring(L, 1, &n);
    const int which = !rule                                  ? 1
                      : n == 4 && !memcmp(rule, "ends", 4)   ? 0
                      : n == 3 && !memcmp(rule, "any", 3)    ? 1
                      : n == 4 && !memcmp(rule, "next", 4)   ? 2
                      : n == 6 && !memcmp(rule, "events", 6) ? 3
                                                             : -1;
    p_lua_pushnumber(L, accept_ui() && which >= 0 && animc_arm(which));
    return 1;
}
static int lua_anim_clock_present(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    const int ok = accept_ui() && (on == 0.0 || on == 1.0);
    if (ok) {
        animc_present_render = on == 1.0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
static int lua_anim_clock_rest(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    const int ok = accept_ui() && animc_installed && (on == 0.0 || on == 1.0);
    if (ok) {
        animc_rest = on == 1.0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- Rows ---- */

static int lua_anim_clock_status(lua_State *L) {
    char out[1024];
    out[0] = 0;
    int n = srow_done("anim_clock_status", out, sizeof(out),
                      accept_ui() ? animc_status(out, sizeof(out)) : 0);
    p_lua_pushlstring(L, out, (size_t)(n > 0 ? n : 0));
    return 1;
}
static int lua_anim_clock_hold_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[384];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = animc_hold_row_text((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_anim_clock_def_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[256];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < ANIMC_DEFINITIONS && floor(index) == index) {
        n = animc_definition_row_text((unsigned)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/render/anim_clock/rust_check.h"
#endif
#else
#include "presentation/render/anim_clock/rust_lua.h"
#endif
