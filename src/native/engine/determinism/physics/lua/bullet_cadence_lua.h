/* Bullet cadence (Lua): gate.bullet_cadence(mode) and gate.bullet_cadence_status()
 * (determinism/physics/bullet_cadence.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/bullet_cadence.md */

#ifndef X4MP_RUST_BULLET_CADENCE /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

/* mode: 'every' or 'observe'; 1 armed. */
static int lua_bullet_cadence(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    int m = mode && length == 5 && !memcmp(mode, "every", 5)     ? BULLET_CADENCE_EVERY
            : mode && length == 7 && !memcmp(mode, "observe", 7) ? BULLET_CADENCE_OBSERVE
                                                                 : BULLET_CADENCE_OFF;
    p_lua_pushnumber(L, m != BULLET_CADENCE_OFF && bullet_cadence_arm(m));
    return 1;
}
static int lua_bullet_cadence_status(lua_State *L) {
    char out[768];
    out[0] = 0;
    int n = srow_done("bullet_cadence_status", out, sizeof(out),
                      accept_ui() ? bullet_cadence_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/physics/bullet_cadence/rust_check.h"
#endif
#else
#include "determinism/physics/bullet_cadence/rust_lua.h"
#endif
