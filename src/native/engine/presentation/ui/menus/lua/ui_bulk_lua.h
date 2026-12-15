/* UI bulk, Lua surface: the gate.ui_bulk* methods of the selection batches (presentation/ui/menus/ui_bulk.h).
 * Callers: tools/dev/native_gate_probe.lua (arming) and native_gate_ui_replay_core.lua S.bulk_* (the rest).
 * Switch: native_gate_ui_bulk_orders (a session default). */

/* gate.ui_bulk(1): after gate.ui_replay, before the first tick (native_gate_ui_bulk_orders). 1, or 0 and
 * why. */
static int lua_ui_bulk(lua_State *L) {
    double on = p_lua_tonumber(L, 1);
    int ok = on == 1 && accept_ui() && uibulk_arm();
    p_lua_pushnumber(L, ok);
    if (ok) {
        return 1;
    }
    const char *why = on == 1 ? uibulk.arm_why : "arguments";
    p_lua_pushlstring(L, why, strlen(why));
    return 2;
}
/* gate.ui_bulk_hold(1|0): hold this client's events from now / stop holding new ones. 1, or 0 (not armed,
 * not capturing). */
static int lua_ui_bulk_hold(lua_State *L) {
    double on = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && (on == 0 || on == 1) ? uibulk_hold_set(on == 1) : 0);
    return 1;
}
/* gate.ui_bulk_count(): the events held now (a unit's boundary for the core). */
static int lua_ui_bulk_count(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && uibulk.armed ? (double)uibulk.held : 0);
    return 1;
}
/* gate.ui_bulk_take(): stops holding; the held events "op:hex:predicted;..." (they stay held for commit or
 * release), nil when none. */
static int lua_ui_bulk_take(lua_State *L) {
    if (!accept_ui() || !uibulk.armed) {
        p_lua_pushnil(L);
        return 1;
    }
    uibulk.holding = 0;
    if (!uibulk.held) {
        p_lua_pushnil(L);
        return 1;
    }
    const size_t capacity = uibulk_text_capacity();
    char *out = malloc(capacity);
    int n = out ? uibulk_held_text(out, capacity) : -1;
    if (n > 0) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    free(out);
    return 1;
}
/* gate.ui_bulk_commit(hex): the held events' record (the core's) goes out as parts; the held events are
 * dropped. The parts count, or 0 and why (nothing went out; the held events stay). */
static int lua_ui_bulk_commit(lua_State *L) {
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 1, &length);
    const char *why = "arguments";
    unsigned parts = 0, n = 0;
    if (accept_ui() && uibulk.armed && text && length && length <= 2u * UIBULK_RECORD_MAX && !(length & 1u)) {
        unsigned char *record = malloc(length / 2u);
        if (!record) {
            why = "memory";
        } else if (!pstk_unhex(text, length, record, (unsigned)(length / 2u), &n) || n != length / 2u) {
            why = "encoding";
        } else {
            parts = uibulk_commit(record, n, &why);
        }
        free(record);
    } else if (length > 2u * UIBULK_RECORD_MAX) {
        why = "too_long";
    }
    p_lua_pushnumber(L, parts);
    if (parts) {
        return 1;
    }
    p_lua_pushlstring(L, why ? why : "-", why ? strlen(why) : 1);
    return 2;
}
/* gate.ui_bulk_release(): the held events into the send queue as they are; how many. */
static int lua_ui_bulk_release(lua_State *L) {
    unsigned n = 0;
    if (accept_ui() && uibulk.armed) {
        n = uibulk.held;
        uibulk_release_held();
    }
    p_lua_pushnumber(L, n);
    return 1;
}
/* A whole record's answer to gate.ui_bulk_part: 1 and the record (hex). */
static int lua_ui_bulk_record(lua_State *L, const unsigned char *record, unsigned size) {
    char *hex = malloc(2u * size + 1u);
    if (!hex) {
        uirep_async_fail("memory");
        p_lua_pushnil(L);
        p_lua_pushlstring(L, "memory", 6);
        return 2;
    }
    pilot_hex(record, size, hex);
    p_lua_pushnumber(L, 1);
    p_lua_pushlstring(L, hex, 2u * size);
    free(hex);
    return 2;
}
/* gate.ui_bulk_part(slot, hex, tick): one part at its apply (every client): 1 and the record (hex) when it is
 * whole, 0 more to come, nil and why when dropped (torn, check); a malformed part stops (164). */
static int lua_ui_bulk_part(lua_State *L) {
    double slot = p_lua_tonumber(L, 1), tick = p_lua_tonumber(L, 3);
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 2, &length);
    unsigned char data[UIREP_EVENT_MAX];
    unsigned n = 0, size = 0;
    const char *why = NULL;
    int r = -2;
    const unsigned char *record = NULL;
    if (accept_ui() && uibulk.armed && isfinite(slot) && floor(slot) == slot && slot >= 1 &&
        slot <= PILOT_SLOTS && isfinite(tick) && tick >= 0 && text &&
        pstk_unhex(text, length, data, sizeof(data), &n)) {
        r = uibulk_part((unsigned)slot, data, n, (uint64_t)tick, &record, &size, &why);
    }
    if (r == 1) {
        return lua_ui_bulk_record(L, record, size);
    }
    if (r == 0) {
        p_lua_pushnumber(L, 0);
        return 1;
    }
    if (r == -2 && uibulk.armed) {
        uirep_async_fail(why ? why : "ui_bulk");
    }
    why = why ? why : "ui_bulk";
    p_lua_pushnil(L);
    p_lua_pushlstring(L, why, strlen(why));
    return 2;
}
/* gate.ui_bulk_event_ok(slot, op, hex): an event of a whole record passes the section rule a single one meets
 * at staging (presentation/ui/replay/ui_replay.h uirep_event_ok; no batch inside a batch): 1, or 0 and
 * why. */
static int lua_ui_bulk_event_ok(lua_State *L) {
    double slot = p_lua_tonumber(L, 1), op = p_lua_tonumber(L, 2);
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 3, &length);
    unsigned char data[UIREP_EVENT_MAX];
    unsigned n = 0;
    const char *why = "ui_bulk_event";
    int ok = accept_ui() && uibulk.armed && isfinite(slot) && floor(slot) == slot && slot >= 1 &&
             slot <= PILOT_SLOTS && isfinite(op) && floor(op) == op && op >= UIREP_OP_LUA_FIRST &&
             op <= 0xff && op != UIBULK_OP_PART && text && pstk_unhex(text, length, data, sizeof(data), &n) &&
             n <= UIREP_EVENT_FIT && uirep_event_ok((unsigned)slot, (unsigned)op, data, n, &why);
    p_lua_pushnumber(L, ok);
    if (ok) {
        return 1;
    }
    why = why ? why : "ui_bulk_event";
    p_lua_pushlstring(L, why, strlen(why));
    return 2;
}
/* gate.ui_bulk_sweep(tick): the stall sweep (every client, every step): the mask of the slots whose partial
 * record was dropped (0 none). */
static int lua_ui_bulk_sweep(lua_State *L) {
    double tick = p_lua_tonumber(L, 1);
    p_lua_pushnumber(
            L, accept_ui() && uibulk.armed && isfinite(tick) && tick >= 0 ? uibulk_sweep((uint64_t)tick) : 0);
    return 1;
}
/* gate.ui_bulk_status(): the UI_BULK_STATUS row's text, nil when it does not fit. */
static int lua_ui_bulk_status(lua_State *L) {
    char out[640];
    int n = accept_ui() ? uibulk_status(out, sizeof(out)) : 0;
    if (n > 0 && (size_t)n < sizeof(out)) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
