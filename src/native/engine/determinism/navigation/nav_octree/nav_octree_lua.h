/* Nav octrees (Lua): the gate.nav_octree methods (determinism/navigation/nav_octree.h): arming, status, the
 * 'octree' input section and its agreement, rows. The probe (tools/dev/native_gate_probe.lua) calls them on
 * the UI thread. core/gate.c includes this file where these functions stood in the unit.
 * History: docs/native/history/nav_octree.md */

#ifndef X4MP_RUST_NAV_OCTREE /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

/* gate.nav_octree(mode, delay, snapshot): mode 'observe', 'sync', 'deadline' or 'agreed'; delay ('deadline'
 * only): ticks from request to showing, 1..NOCT_DELAY_MAX; snapshot 1 builds every octree from its request's
 * join snapshot (native_gate_nav_octree_snapshot). 1 armed. */
static int lua_nav_octree(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    double delay = p_lua_tonumber(L, 2);
    int m = mode && length == 7 && !memcmp(mode, "observe", 7)    ? NOCT_OBSERVE
            : mode && length == 4 && !memcmp(mode, "sync", 4)     ? NOCT_SYNC
            : mode && length == 8 && !memcmp(mode, "deadline", 8) ? NOCT_DEADLINE
            : mode && length == 6 && !memcmp(mode, "agreed", 6)   ? NOCT_AGREED
                                                                  : NOCT_OFF;
    unsigned ticks = m == NOCT_DEADLINE && isfinite(delay) && delay >= 1 && delay <= NOCT_DELAY_MAX &&
                                     floor(delay) == delay
                             ? (unsigned)delay
                             : 0;
    double snapshot = p_lua_tonumber(L, 3);
    p_lua_pushnumber(L, m != NOCT_OFF && (m != NOCT_DEADLINE || ticks) && (snapshot == 0 || snapshot == 1) &&
                                noct_arm(m, ticks, snapshot == 1));
    return 1;
}
/* gate.nav_octree_status(): the NAV_OCTREE row, or nil. */
static int lua_nav_octree_status(lua_State *L) {
    char out[6144];
    out[0] = 0;
    int n = srow_done("nav_octree_status", out, sizeof(out), accept_ui() ? noct_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Agreement through the input wire ---- */

/* gate.nav_octree_report(): this client's 'octree' input section (40 hex digits), nil when every index is
 * shown. */
static int lua_nav_octree_report(lua_State *L) {
    char out[2 * NOCT_REPORT_BYTES + 1];
    int n = accept_ui() ? noct_report_text(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* The slots whose blobs admitted at tick are not their own client's (bit k-1: slot k): the relay's stand-ins
 * for a dropped or absent slot (pilot_slot_present), at the tick those blobs were proposed (protocol 5 keeps
 * wire_lookahead at the source's lag). Every client takes the same permits, so the same mask. Also used by
 * gate.nav_mesh_agree. */
static unsigned noct_silent_slots(unsigned clients, uint64_t tick) {
    const uint64_t lag = (uint64_t)wire_lookahead + 1u;
    if (tick < lag) {
        return 0;
    }
    unsigned silent = 0;
    for (unsigned k = 1; k <= clients && k <= PILOT_SLOTS; k++) {
        if (!pilot_slot_present(k, tick - lag)) {
            silent |= 1u << (k - 1);
        }
    }
    return silent;
}
/* gate.nav_octree_agree(tick, clients, payloads): every slot's admitted 'octree' section, comma separated (''
 * for none); the receipt for the declared state, nil when refused. A slot that does not play at those blobs'
 * proposal tick is not waited for (noct_silent_slots). */
static int lua_nav_octree_agree(lua_State *L) {
    double tick = p_lua_tonumber(L, 1), clients = p_lua_tonumber(L, 2);
    const char *payloads = p_lua_tolstring(L, 3, NULL);
    char out[160];
    int n = 0;
    if (accept_ui() && isfinite(tick) && tick >= 0 && floor(tick) == tick && isfinite(clients) &&
        floor(clients) == clients && clients >= 1 && clients <= GATE_CLIENTS_MAX && clients == wire_clients) {
        n = noct_agree_text((uint64_t)tick, (unsigned)clients, payloads,
                            noct_silent_slots((unsigned)clients, (uint64_t)tick), out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Rows ---- */

/* gate.nav_octree_lookup_row(index): the per-frame lookup and invalidation rows ('deadline', 'agreed'). */
static int lua_nav_octree_lookup_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[256];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = noct_look_text((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* gate.nav_octree_row(index): the NAV_OCTREE_ROW of that shown octree, or nil. */
static int lua_nav_octree_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[256];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = noct_row_text((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/navigation/nav_octree/rust_check.h"
#endif
#else
#include "determinism/navigation/nav_octree/rust_lua.h"
#endif
