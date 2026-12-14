/* Contact orient (Lua): gate.contact_orient(mode) and gate.contact_orient_status()
 * (determinism/physics/contact_orient.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/contact_orient.md */

#ifndef X4MP_RUST_CONTACT_ORIENT /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

/* mode: 'on', 'observe' or 'reverse'; 1 armed, 0 refused. */
static int lua_contact_orient(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    const int m = mode && length == 2 && !memcmp(mode, "on", 2)        ? CORIENT_ON
                  : mode && length == 7 && !memcmp(mode, "observe", 7) ? CORIENT_OBSERVE
                  : mode && length == 7 && !memcmp(mode, "reverse", 7) ? CORIENT_REVERSE
                                                                       : CORIENT_OFF;
    p_lua_pushnumber(L, m != CORIENT_OFF && corient_arm(m));
    return 1;
}
static int lua_contact_orient_status(lua_State *L) {
    char out[1536];
    out[0] = 0;
    int n = srow_done("contact_orient_status", out, sizeof(out),
                      accept_ui() ? corient_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/physics/contact_orient/rust_check.h"
#endif
#else
#include "determinism/physics/contact_orient/rust_lua.h"
#endif
