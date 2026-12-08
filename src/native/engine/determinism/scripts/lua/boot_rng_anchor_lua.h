/* Boot RNG anchor, Lua functions: gate.boot_rng_anchor(seed, mask) arms it before the load; _status() reads
 * it. The seed is 16 lower-case hex digits, the mask 1..7. It is refused once the script RNG's phase 2 is
 * armed.
 * Module: determinism/scripts/boot_rng_anchor.h. */

static int lua_boot_rng_anchor(lua_State *L) {
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 1, &length);
    uint64_t seed = 0;
    int ok = text && length == 16;
    for (size_t i = 0; ok && i < 16; i++) {
        char c = text[i];
        unsigned v = c >= '0' && c <= '9'   ? (unsigned)(c - '0')
                     : c >= 'a' && c <= 'f' ? (unsigned)(c - 'a' + 10)
                                            : 16u;
        if (v > 15) {
            ok = 0;
        } else {
            seed = (seed << 4) | v;
        }
    }
    double mask = p_lua_tonumber(L, 2);
    if (!isfinite(mask) || mask < 1 || mask > 7 || floor(mask) != mask) {
        ok = 0;
    }
    p_lua_pushnumber(L, ok && !script_rng_phase2_armed() && boot_rng_anchor_arm(seed, (unsigned)mask));
    return 1;
}
static int lua_boot_rng_anchor_status(lua_State *L) {
    char out[384];
    int n = accept_ui() ? boot_rng_anchor_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
