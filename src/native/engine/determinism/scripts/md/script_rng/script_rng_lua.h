/* Script RNG, Lua functions: gate.script_rng(mode, mask, rows[, options]) arms it, mode 'key' or 'observe',
 * mask 1..7, rows 0 or 1; _status() and _row(index) read it.
 * Module: determinism/scripts/md/script_rng.h. */

#ifndef X4MP_RUST_SCRIPT_RNG /* the C Lua methods; Rust: rust_lua.h */
/* ---- Turn on ---- */

static int lua_script_rng(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    double mask = p_lua_tonumber(L, 2), rows = p_lua_tonumber(L, 3);
    double options = p_lua_tonumber(L, 4); /* absent: 0 */
    int m = mode && length == 3 && !memcmp(mode, "key", 3)       ? SCRIPT_RNG_KEY
            : mode && length == 7 && !memcmp(mode, "observe", 7) ? SCRIPT_RNG_OBSERVE
                                                                 : -1;
    p_lua_pushnumber(L, m >= 0 && isfinite(mask) && mask >= 1 && mask <= 7 && floor(mask) == mask &&
                                (rows == 0 || rows == 1) && isfinite(options) && options >= 0 &&
                                options <= SCRIPT_RNG_OPTIONS && floor(options) == options &&
                                script_rng_arm(m, (unsigned)mask, rows == 1, (unsigned)options));
    return 1;
}

/* ---- Status and rows ---- */

static int lua_script_rng_status(lua_State *L) {
    char out[2560];
    out[0] = 0;
    int n = srow_done("script_rng_status", out, sizeof(out),
                      accept_ui() ? script_rng_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_script_rng_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[640];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = script_rng_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/md/script_rng/rust_check.h"
#endif
#else
#include "determinism/scripts/md/script_rng/rust_lua.h"
#endif
