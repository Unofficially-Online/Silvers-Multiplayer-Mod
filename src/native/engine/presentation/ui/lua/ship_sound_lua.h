/* Ship sound RNG, Lua surface: gate.ship_sound_rng(mode), gate.ship_sound_rng_status().
 * The probe arms presentation/ui/ship_sound.h before the first admitted frame and reads its row.
 * Turn on: native_gate_ship_sound_rng = 'split' (on in every session; 'observe' only counts).
 * History: docs/native/history/ship_sound.md */

#ifndef X4MP_RUST_SHIP_SOUND /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (all from tools/dev/native_gate_probe.lua).
 *   lua_ship_sound_rng(mode)        'split' or 'observe'; 1 armed
 *   lua_ship_sound_rng_status()     the SHIP_SOUND_RNG row */

/* ---- Lua bindings ---- */

static int lua_ship_sound_rng(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    int m = mode && length == 5 && !memcmp(mode, "split", 5)     ? SS_SPLIT
            : mode && length == 7 && !memcmp(mode, "observe", 7) ? SS_OBSERVE
                                                                 : SS_OFF;
    p_lua_pushnumber(L, m != SS_OFF && ss_arm(m));
    return 1;
}
static int lua_ship_sound_rng_status(lua_State *L) {
    char out[512];
    out[0] = 0;
    int n = srow_done("ship_sound_rng_status", out, sizeof(out),
                      accept_ui() ? ss_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/ui/ship_sound/rust_check.h"
#endif
#else
#include "presentation/ui/ship_sound/rust_lua.h"
#endif
