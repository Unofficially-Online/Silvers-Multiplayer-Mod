/* Lua functions (gate.*) of determinism/attention/view_points/view_points.h.
 * Moved out of core/gate.c unchanged; core/gate.c includes this file at their place in the unit. */
#ifndef X4MP_RUST_VIEW_POINTS /* the C Lua methods; Rust: rust_lua.h */
static int lua_view_points(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    int m = mode && length == 7 && !memcmp(mode, "players", 7)   ? VIEW_PLAYERS
            : mode && length == 7 && !memcmp(mode, "observe", 7) ? VIEW_OBSERVE
                                                                 : VIEW_OFF;
    p_lua_pushnumber(L, m != VIEW_OFF && view_arm(m));
    return 1;
}
static int lua_view_points_frame(lua_State *L) {
    double tick = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, isfinite(tick) && tick >= 1 && tick < 9007199254740992.0 && floor(tick) == tick &&
                                view_frame((uint64_t)tick));
    return 1;
}
static int lua_view_points_rows(lua_State *L) {
    p_lua_pushnumber(L, view_rows_arm());
    return 1;
}
static int lua_view_points_triggers(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    int m = mode && length == 5 && !memcmp(mode, "block", 5)     ? VIEW_TRIGGER_BLOCK
            : mode && length == 7 && !memcmp(mode, "observe", 7) ? VIEW_TRIGGER_OBSERVE
                                                                 : VIEW_TRIGGER_OFF;
    p_lua_pushnumber(L, m != VIEW_TRIGGER_OFF && view_triggers_arm(m));
    return 1;
}
/* gate.view_points_ui('block'|'observe'): native_gate_view_ui, determinism/attention/view_points/view_points.h. */
static int lua_view_points_ui(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    int m = mode && length == 5 && !memcmp(mode, "block", 5)     ? VIEW_UI_BLOCK
            : mode && length == 7 && !memcmp(mode, "observe", 7) ? VIEW_UI_OBSERVE
                                                                 : VIEW_UI_OFF;
    p_lua_pushnumber(L, m != VIEW_UI_OFF && view_ui_arm(m));
    return 1;
}
static int lua_view_points_source(lua_State *L) {
    size_t length = 0;
    const char *name = p_lua_tolstring(L, 1, &length);
    char text[8] = {0};
    int ok = name && length > 0 && length < sizeof(text);
    if (ok) {
        memcpy(text, name, length);
    }
    p_lua_pushnumber(L, ok && view_source_arm(text));
    return 1;
}
/* gate.view_points_mask(0..255): native_gate_view_points_mask, determinism/attention/view_points/view_points.h (bit k-1 = slot k). */
static int lua_view_points_mask(lua_State *L) {
    p_lua_pushnumber(L, view_mask_arm(p_lua_tonumber(L, 1)));
    return 1;
}
/* gate.view_present(0|1|2): native_gate_view_present off, 'left' or 'all', determinism/attention/view_points/view_points.h (a slot nobody is at is no view point). */
static int lua_view_present(lua_State *L) {
    p_lua_pushnumber(L, view_present_arm(p_lua_tonumber(L, 1)));
    return 1;
}
/* Phantom players (determinism/attention/view_points/view_points.h): gate.view_phantoms(hop, stagger), then gate.view_phantom_route("id,id,..") per player
 * (saved IDs, 1..16 hex digits each, at most VIEW_EXTRA_STOPS). 1 = taken. */
static int lua_view_phantoms(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && view_extra_arm(p_lua_tonumber(L, 1), p_lua_tonumber(L, 2)));
    return 1;
}
static int lua_view_phantom_route(lua_State *L) {
    size_t size = 0;
    const char *text = p_lua_tolstring(L, 1, &size);
    uint64_t ids[VIEW_EXTRA_STOPS];
    unsigned n = 0, digits = 0;
    uint64_t v = 0;
    int ok = accept_ui() && text && size;
    for (size_t i = 0; ok && i <= size; i++) {
        const char c = i < size ? text[i] : ',';
        if (c == ',') {
            if (!digits || n >= VIEW_EXTRA_STOPS) {
                ok = 0;
            } else {
                ids[n++] = v;
                v = 0;
                digits = 0;
            }
        } else {
            unsigned d = (unsigned)(c >= '0' && c <= '9'   ? c - '0'
                                    : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                                           : 16);
            if (d > 15 || ++digits > 16) {
                ok = 0;
            } else {
                v = (v << 4) | d;
            }
        }
    }
    p_lua_pushnumber(L, ok && view_extra_route(ids, n));
    return 1;
}
static int lua_view_points_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[512];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = view_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_view_points_status(lua_State *L) {
    char out[2048];
    out[0] = 0;
    int n = srow_done("view_points_status", out, sizeof(out),
                      accept_ui() ? view_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* gate.view_points_max(): how many view points (and stand-ins) the gate keeps (VIEW_MAX; the probe's checks use it). */
static int lua_view_points_max(lua_State *L) {
    p_lua_pushnumber(L, VIEW_MAX);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/attention/view_points/rust_check.h"
#endif
#else
#include "determinism/attention/view_points/rust_lua.h"
#endif
