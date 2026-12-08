/* Creation RNG (Lua): gate.creation_rng_config(manifest, preimage), gate.creation_rng_status(),
 * gate.creation_rng_ack_status() and gate.creation_rng_row(scope, part) (determinism/random/creation_rng.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/creation_rng.md */

/* ---- Configuration ---- */

/* The receipt and the ACK, or nil. A refusal in a running session stops the gate (75). */
static int lua_creation_rng_config(lua_State *L) {
    size_t length = 0, preimage_length = 0;
    const char *manifest = p_lua_tolstring(L, 1, &length);
    const char *preimage = p_lua_tolstring(L, 2, &preimage_length);
    char out[768], ack[384];
    int ok = GetCurrentThreadId() == ui_thread &&
             creation_rng_configure(manifest, length, preimage, preimage_length);
    int n = ok ? creation_rng_receipt(out, sizeof(out)) : 0;
    int m = n ? creation_rng_ack(ack, sizeof(ack)) : 0;
    if ((!n || !m) && stats.active) {
        finish(75);
    }
    if (n && m) {
        p_lua_pushlstring(L, out, (size_t)n);
        p_lua_pushlstring(L, ack, (size_t)m);
        return 2;
    }
    p_lua_pushnil(L);
    return 1;
}

/* ---- Status and rows ---- */

static int lua_creation_rng_status(lua_State *L) {
    char out[768];
    int n = accept_ui() ? creation_rng_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_creation_rng_ack_status(lua_State *L) {
    char out[384];
    int n = accept_ui() ? creation_rng_ack_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* scope 1..2, part 0..1. */
static int lua_creation_rng_row(lua_State *L) {
    double scope = p_lua_tonumber(L, 1), part = p_lua_tonumber(L, 2);
    char out[1536];
    int n = 0;
    if (accept_ui() && isfinite(scope) && isfinite(part) && scope >= 1 && scope <= 2 &&
        floor(scope) == scope && part >= 0 && part <= 1 && floor(part) == part) {
        n = creation_rng_row((unsigned)scope, (unsigned)part, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
