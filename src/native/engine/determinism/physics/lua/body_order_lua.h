/* Body order (Lua): gate.body_order(mode), gate.body_order_status() and gate.body_order_row(i)
 * (determinism/physics/body_order.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/body_order.md */

/* ---- Arming ---- */

/* mode: 'sort' or 'observe'; 1 armed. */
static int lua_body_order(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    int m = mode && length == 4 && !memcmp(mode, "sort", 4)      ? BORDER_SORT
            : mode && length == 7 && !memcmp(mode, "observe", 7) ? BORDER_OBSERVE
                                                                 : BORDER_OFF;
    p_lua_pushnumber(L, m != BORDER_OFF && border_arm(m));
    return 1;
}

/* ---- Status and rows ---- */

static int lua_body_order_status(lua_State *L) {
    char out[2048];
    out[0] = 0;
    int n = srow_done("body_order_status", out, sizeof(out),
                      accept_ui() ? border_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_body_order_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1), final = p_lua_tonumber(L, 2);
    char out[256];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = border_row_text((uint64_t)index, final == 1, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
