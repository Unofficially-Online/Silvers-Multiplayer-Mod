/* Render RNG, Lua surface: gate.render_rng_split(mode), gate.render_rng_split_status().
 * The probe arms presentation/render/render_rng.h before the first step and reads its row.
 * Turn on: native_gate_render_rng_split (on in every session; 'observe' counts without the swap).
 * History: docs/native/history/render_rng.md */

#ifndef X4MP_RUST_RENDER_RNG /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (all from tools/dev/native_gate_probe.lua, UI thread).
 *   lua_render_rng_split(mode)        'split' or 'observe'; 1 armed
 *   lua_render_rng_split_status()     RENDER_RNG_SPLIT_STOP */

/* ---- Lua bindings ---- */

static int lua_render_rng_split(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    int m = mode && length == 5 && !memcmp(mode, "split", 5)     ? RENDER_RNG_SPLIT
            : mode && length == 7 && !memcmp(mode, "observe", 7) ? RENDER_RNG_OBSERVE
                                                                 : RENDER_RNG_OFF;
    p_lua_pushnumber(L, m != RENDER_RNG_OFF && render_rng_arm(m));
    return 1;
}
static int lua_render_rng_split_status(lua_State *L) {
    char out[640];
    out[0] = 0;
    int n = srow_done("render_rng_split_status", out, sizeof(out),
                      accept_ui() ? render_rng_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/render/render_rng/rust_check.h"
#endif
#else
#include "presentation/render/render_rng/rust_lua.h"
#endif
