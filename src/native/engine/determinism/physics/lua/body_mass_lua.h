/* Body mass (Lua): gate.body1_mass_census(), the census row of determinism/physics/body_mass.h.
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/body_mass.md */

#ifndef X4MP_RUST_BODY_MASS /* the C Lua methods; Rust: rust_lua.h */
/* ---- Census ---- */

/* The body manager behind the first bound ship's first record: all its bodies, not only the fixture's.
 * Read only: a check of the Linux gate's native_gate_body1_mass. */
static int lua_body1_mass_census(lua_State *L) {
    unsigned char *manager = NULL;
    body_mass_census_t census;
    char out[256];
    if (!stats.active || GetCurrentThreadId() != ui_thread) {
        p_lua_pushnil(L);
        return 1;
    }
    for (unsigned actor = 1; actor <= ACTOR_CAPACITY && !manager; actor++) {
        unsigned char *object = actor_components[actor - 1], *record = NULL;
        uint64_t id = 0;
        if (!actor_is_ship(actor) || !object || !read_local(object + 8, &id, 8) ||
            id != actor_ids[actor - 1] || !sample_read(object + 0x260, &record, 8) || !record) {
            continue;
        }
        manager = body_mass_manager(sample_read, object, record, 0x1b8u);
    }
    if (!manager || !body_mass_census(sample_read, manager, &census)) {
        p_lua_pushnil(L);
        return 1;
    }
    int n = body_mass_census_text(&census, out, sizeof(out));
    p_lua_pushlstring(L, out, (size_t)n);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/physics/body_mass/rust_check.h"
#endif
#else
#include "determinism/physics/body_mass/rust_lua.h"
#endif
