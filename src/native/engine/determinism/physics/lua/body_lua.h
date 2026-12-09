/* Body (Lua): gate.body(actor, which), a fixture ship's physics body as a BODY row
 * (determinism/physics/body.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/body.md */

#ifndef X4MP_RUST_BODY /* the C Lua methods; Rust: rust_lua.h */
/* ---- Rows ---- */

static int lua_body(lua_State *L) {
    double actor = p_lua_tonumber(L, 1), which = p_lua_tonumber(L, 2);
    char out[1024];
    uint64_t id;
    if (!stats.active || GetCurrentThreadId() != ui_thread || !actor_number_is_ship(actor) || which < 0 ||
        which > 1 || floor(which) != which) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned i = (unsigned)actor - 1;
    unsigned char *object = actor_components[i];
    if (!object || !read_local(object + 8, &id, 8) || id != actor_ids[i] ||
        !body_state(object, (unsigned)which, out)) {
        p_lua_pushnil(L);
        return 1;
    }
    p_lua_pushlstring(L, out, strlen(out));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/physics/body/rust_check.h"
#endif
#else
#include "determinism/physics/body/rust_lua.h"
#endif
