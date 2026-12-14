/* UI exports, Lua surface: arming, the exports to block or relay, the captured calls, the rows.
 * The probe arms presentation/ui/replay/ui_exports.h before the snapshot load and relays the captured calls.
 * Turn on: native_gate_ui_exports = 'observe' | 'block' (off in sessions; soak overlays with --ui-guard).
 * History: docs/native/history/ui_exports.md */

#ifndef X4MP_RUST_UI_EXPORTS /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (tools/dev/native_gate_probe.lua unless named, UI thread).
 *   lua_ui_exports(mode)                'observe' or 'block', before the snapshot load; 1 armed
 *   lua_ui_exports_relay_kinds(n, k)    relay a hooked export; 1 done
 *   lua_ui_exports_block(name)          mark a hooked export for 'block'; 1 if hooked
 *   lua_ui_exports_take()               the probe and tools/dev/native_gate_ffi_relay_core.lua: the oldest
 *                                       captured UI call as hex, or nil
 *   lua_ui_exports_name(i)              hooked export i's name, or nil
 *   lua_ui_exports_address(i)           hooked export i's original entry, for the relay's replay
 *   lua_ui_exports_relay(1|0)           brackets the probe's apply of relayed calls; the depth
 *   lua_ui_exports_status()             the UI_EXPORTS row
 *   lua_ui_exports_row(i)               UI_EXPORT_ROW i, nil past the last */

/* ---- Arming and marks ---- */

static int lua_ui_exports(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    int m = mode && length == 7 && !memcmp(mode, "observe", 7) ? UX_OBSERVE
            : mode && length == 5 && !memcmp(mode, "block", 5) ? UX_BLOCK
                                                               : UX_OFF;
    p_lua_pushnumber(L, m != UX_OFF && ux_arm(m));
    return 1;
}
static int lua_ui_exports_relay_kinds(lua_State *L) {
    size_t length = 0, count = 0;
    const char *name = p_lua_tolstring(L, 1, &length), *kinds = p_lua_tolstring(L, 2, &count);
    p_lua_pushnumber(L, name && kinds && ux_installed && ux_mark_relay(name, length, kinds, count));
    return 1;
}

/* ---- The captured calls ---- */

static int lua_ui_exports_take(lua_State *L) {
    char out[2 * UX_RECORD + 1];
    int n = accept_ui() ? ux_take(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_ui_exports_name(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    if (isfinite(index) && index >= 0 && index < ux_count && floor(index) == index) {
        p_lua_pushlstring(L, ux_name[(unsigned)index], strlen(ux_name[(unsigned)index]));
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* A number: user-mode addresses fit a double. The relay calls it through a function pointer because X4
 * refuses some FFI symbols to extension code; the pointer neither resolves a symbol nor passes the stub. */
static int lua_ui_exports_address(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    if (ux_installed && isfinite(index) && index >= 0 && index < ux_count && floor(index) == index) {
        p_lua_pushnumber(L, (double)(uintptr_t)ux_target[(unsigned)index]);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_ui_exports_block(lua_State *L) {
    size_t length = 0;
    const char *name = p_lua_tolstring(L, 1, &length);
    p_lua_pushnumber(L, name && ux_installed && ux_mark_block(name, length));
    return 1;
}

/* ---- Rows and the relay's bracket ---- */

static int lua_ui_exports_status(lua_State *L) {
    char out[1536];
    out[0] = 0;
    int n = srow_done("ui_exports_status", out, sizeof(out), accept_ui() ? ux_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_ui_exports_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[256];
    int n = accept_ui() && isfinite(index) && index >= 0 && floor(index) == index
                    ? ux_row_text((uint64_t)index, out, sizeof(out))
                    : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* Calls inside the bracket are not UI writes. */
static int lua_ui_exports_relay(lua_State *L) {
    double on = p_lua_tonumber(L, 1);
    if (on == 1) {
        InterlockedIncrement(&ux_relay_depth);
    } else if (InterlockedCompareExchange(&ux_relay_depth, 0, 0) > 0) {
        InterlockedDecrement(&ux_relay_depth);
    }
    p_lua_pushnumber(L, (double)InterlockedCompareExchange(&ux_relay_depth, 0, 0));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/ui/replay/ui_exports/rust_check.h"
#endif
#else
#include "presentation/ui/replay/ui_exports/rust_lua.h"
#endif
