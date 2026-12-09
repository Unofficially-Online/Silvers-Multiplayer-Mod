/* Foot predict, Lua surface: gate.foot_predict(mode), gate.foot_predict_rows(), gate.foot_predict_status()
 * and gate.foot_predict_row(cursor), which return the row at the cursor and the next cursor.
 * The probe arms it before the start (native_gate_foot_predict, on by default) and drains the rows.
 * History: docs/native/history/foot_predict.md */

#ifndef X4MP_RUST_FOOT_PREDICT /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* gate.foot_predict(mode): 'present' | 'observe'. */
static int lua_foot_predict(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    p_lua_pushnumber(L, fpred_arm(fpred_mode_of(mode, length), used));
    return 1;
}
static int lua_foot_predict_rows(lua_State *L) {
    p_lua_pushnumber(L, fpred_rows_arm(used));
    return 1;
}

/* ---- Status and rows ---- */

static int lua_foot_predict_status(lua_State *L) {
    char out[4096];
    out[0] = 0;
    int n = srow_done("foot_predict_status", out, sizeof(out),
                      accept_ui() ? fpred_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* The row at the cursor (or the oldest kept) and the next cursor; nil when there is none yet. */
static int lua_foot_predict_row(lua_State *L) {
    char out[320];
    double cursor = p_lua_tonumber(L, 1);
    uint64_t next = 0;
    int n = accept_ui() && isfinite(cursor) && cursor >= 0 && floor(cursor) == cursor
                    ? fpred_row_text((uint64_t)cursor, out, sizeof(out), &next)
                    : 0;
    if (!n) {
        p_lua_pushnil(L);
        return 1;
    }
    p_lua_pushlstring(L, out, (size_t)n);
    p_lua_pushnumber(L, (double)next);
    return 2;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/on_foot/foot_predict/rust_check.h"
#endif
#else
#include "players/on_foot/foot_predict/rust_lua.h"
#endif
