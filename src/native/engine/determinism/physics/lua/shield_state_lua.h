/* Shield state (Lua): gate.world_hash_shields(mode) and gate.world_hash_shields_status()
 * (determinism/physics/shield_state.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/shield_state.md */

#ifndef X4MP_RUST_SHIELD_STATE /* the C Lua methods; Rust: rust_lua.h */
/* ---- The world hash's shields ---- */

/* mode: 'canonical' (native_gate_world_hash_shields), before the world hash's first capture. */
static int lua_world_hash_shields(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    p_lua_pushnumber(L, mode && length == 9 && !memcmp(mode, "canonical", 9) &&
                                (shield_canonical || (!world_hash_scans && shield_canonical_pins())) &&
                                (shield_canonical = 1));
    return 1;
}
static int lua_world_hash_shields_status(lua_State *L) {
    char out[96];
    status_row row = status_begin(out, sizeof(out));
    status_text(&row, "mode", shield_canonical ? "canonical" : "off");
    status_u64(&row, "canonical", shield_canonical_count);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/physics/shield_state/rust_check.h"
#endif
#else
#include "determinism/physics/shield_state/rust_lua.h"
#endif
