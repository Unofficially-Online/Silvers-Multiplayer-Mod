/* Hybrid sectors (Lua): gate.hybrid and gate.hybrid_back arm; frame, proposal, apply, census, private,
 * inside and status follow.
 * Module: determinism/attention/hybrid.h. core/gate.c includes this file where they stood.
 * History: docs/native/history/hybrid.md */

/* ---- Arming ---- */

/* hybrid_back(tick), before the first frame. */
static int lua_hybrid_back(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && hyb_back_arm(p_lua_tonumber(L, 1)));
    return 1;
}
/* hybrid(owners mask, tick, poses), before the first frame. */
static int lua_hybrid(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() &&
                                hyb_arm(p_lua_tonumber(L, 1), p_lua_tonumber(L, 2), p_lua_tonumber(L, 3)));
    return 1;
}

/* ---- Every frame and the 'hybrid' input section ---- */

/* hybrid_frame(tick), after the view points' latch. */
static int lua_hybrid_frame(lua_State *L) {
    double tick = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && isfinite(tick) && tick >= 0 && floor(tick) == tick &&
                                hyb_frame((uint64_t)tick));
    return 1;
}
/* hybrid_proposal(tick, budget): this client's record as hex, or nil. */
static int lua_hybrid_proposal(lua_State *L) {
    double tick = p_lua_tonumber(L, 1), budget = p_lua_tonumber(L, 2);
    char out[2 * HYB_RECORD_MAX + 1];
    int n = 0;
    if (accept_ui() && isfinite(tick) && tick >= 0 && floor(tick) == tick && isfinite(budget) &&
        budget >= 0 && budget <= 2 * INPUT_MUX_MAX && floor(budget) == budget) {
        n = hyb_proposal_text((uint64_t)tick, (unsigned)budget, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* hybrid_apply(tick, clients, payloads): every client's admitted record checked; the receipt, or nil. */
static int lua_hybrid_apply(lua_State *L) {
    double tick = p_lua_tonumber(L, 1), clients = p_lua_tonumber(L, 2);
    const char *payloads = p_lua_tolstring(L, 3, NULL);
    char out[128];
    int n = 0;
    if (accept_ui() && isfinite(tick) && tick >= 1 && floor(tick) == tick && isfinite(clients) &&
        floor(clients) == clients && clients >= 1 && clients <= GATE_CLIENTS_MAX && clients == wire_clients) {
        n = hyb_apply_text((uint64_t)tick, (unsigned)clients, payloads, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Census and the declared state ---- */

/* hybrid_census(tick), after a census capture: the outside state and the summary. */
static int lua_hybrid_census(lua_State *L) {
    double tick = p_lua_tonumber(L, 1);
    if (accept_ui() && isfinite(tick) && tick >= 0 && floor(tick) == tick &&
        hyb_census_text((uint64_t)tick)) {
        p_lua_pushlstring(L, hyb_cen_state, strlen(hyb_cen_state));
        p_lua_pushlstring(L, hyb_cen_summary, strlen(hyb_cen_summary));
        return 2;
    }
    p_lua_pushnil(L);
    return 1;
}
/* hybrid_private(slot): 1 when that slot is an owner, so its sector's state is private. */
static int lua_hybrid_private(lua_State *L) {
    double slot = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, isfinite(slot) && slot >= 1 && slot <= HYB_SLOTS && floor(slot) == slot &&
                                hyb_slot_private((unsigned)slot));
    return 1;
}
/* hybrid_inside(runtime ID): 1 when the object is inside an owned sector. */
static int lua_hybrid_inside(lua_State *L) {
    double runtime = p_lua_tonumber(L, 1);
    unsigned char *object = NULL;
    if (accept_ui() && hyb_active && isfinite(runtime) && runtime > 0 && runtime < 9007199254740992.0 &&
        floor(runtime) == runtime) {
        object = hyb_lookup((uint64_t)runtime);
    }
    p_lua_pushnumber(L, object && hyb_inside(object) != 0);
    return 1;
}

/* ---- Status ---- */

static int lua_hybrid_status(lua_State *L) {
    char out[1536];
    out[0] = 0;
    int n = srow_done("hybrid_status", out, sizeof(out), accept_ui() ? hyb_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
