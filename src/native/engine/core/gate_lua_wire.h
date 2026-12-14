/* Gate Lua wire: the wire methods: wire, propose, report, lookahead, peer_links, wire_crypto, sync_view.
 * The probe uses them to pick the protocol, stage and seal this client's input, and read the wire's status.
 * Turn on: native_gate_clients (protocol 3), native_gate_lookahead (1); peer links, crypto when configured.
 * Limits: configuration only before gate.start/boot; after a UI reload only the same values return 1.
 * History: docs/native/history/gate_lua_wire.md */

#ifndef X4MP_RUST_GATE_LUA_WIRE /* the C module; Rust: src/native/rust/engine */
/* Entry points (Lua methods; the probe on the UI thread).
 *   gate.wire(version, clients)       before the start (x4gate_wire)
 *   gate.lookahead(k)                 before the start (x4gate_lookahead)
 *   gate.propose(tick, blob)          every probe tick before the report: stages a protocol 3 blob
 *   gate.report(tick, hash, input)    every probe tick: seals the digest and the input
 *   gate.peer_links(m, port)          before the start (core/net/peer.h)
 *   gate.wire_crypto(credential)      before the start (core/net/wire_crypto_gate.h)
 *   gate.sync_view(), lookahead_status(), peer_status(), wire_crypto_status()   the status rows
 *   report_blob(tick, hash, blob, n)  gate.report's protocol 3 path (also the Linux gate) */

/* ---- Protocol and window ---- */

static int lua_wire(lua_State *L) {
    double version = p_lua_tonumber(L, 1), clients = p_lua_tonumber(L, 2);
    int ok = 0;
    if (isfinite(version) && isfinite(clients) && floor(version) == version && floor(clients) == clients &&
        version >= 2 && version <= 3 && clients >= 2 && clients <= GATE_CLIENTS_MAX &&
        (version == 2 || p_lua_rawseti)) {
        ok = x4gate_wire((unsigned)version, (unsigned)clients);
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
static int lua_lookahead(lua_State *L) {
    double k = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, isfinite(k) && floor(k) == k && k >= 0 && k <= GATE_LOOKAHEAD_MAX && p_lua_rawseti &&
                                x4gate_lookahead((unsigned)k));
    return 1;
}

/* ---- Proposal and report ---- */

/* Protocol 3: the tick's report seals the proposal blob, as it seals protocol 2's command. */
static int report_blob(uint64_t tick, const char *hash, const char *blob, size_t length) {
    int staged = blob_staged_set && blob_staged_tick == tick;
    if (!blob) {
        blob = staged ? blob_staged : "";
        length = strlen(blob);
    } else if (!gate_blob_valid(blob, length) || (staged && strcmp(blob, blob_staged))) {
        return 0;
    }
    if (stats.report_tick == tick && strcmp(blob, blob_proposal)) {
        return 0;
    }
    int ok = x4gate_report(tick, hash);
    if (ok) {
        memcpy(blob_proposal, blob, length + 1);
    }
    return ok;
}
/* After the report only the sealed blob passes. */
static int lua_propose(lua_State *L) {
    size_t length = 0;
    double tick = p_lua_tonumber(L, 1);
    const char *blob = p_lua_tolstring(L, 2, &length);
    int ok = 0;
    if (wire_version == 3 && stats.active && accept_ui() && isfinite(tick) && tick >= 0 &&
        floor(tick) == tick && (uint64_t)tick == stats.issued && gate_blob_valid(blob, length)) {
        if (stats.report_tick == stats.issued) {
            ok = !strcmp(blob, blob_proposal);
        } else {
            memcpy(blob_staged, blob, length + 1);
            blob_staged_tick = stats.issued;
            blob_staged_set = 1;
            ok = 1;
        }
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
static int lua_report(lua_State *L) {
    size_t command_length = 0;
    const char *command = p_lua_tolstring(L, 3, &command_length);
    if (wire_version == 3) {
        p_lua_pushnumber(L, report_blob((uint64_t)p_lua_tonumber(L, 1), p_lua_tolstring(L, 2, NULL), command,
                                        command_length));
        return 1;
    }
    if (!command) {
        command = "00000000";
    } else if (command_length != 8) {
        p_lua_pushnumber(L, 0);
        return 1;
    }
    uint64_t tick = (uint64_t)p_lua_tonumber(L, 1);
    if (!gate_command_valid(command) || (stats.report_tick == tick && strcmp(command, proposal))) {
        p_lua_pushnumber(L, 0);
        return 1;
    }
    int ok = x4gate_report(tick, p_lua_tolstring(L, 2, NULL));
    if (ok) {
        memcpy(proposal, command, 9);
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- Peer links and crypto ---- */

/* m = 0..8-k after gate.lookahead(k >= 1), -1 off; port = the relay's NGNAT rendezvous port, or 0. */
static int lua_peer_links(lua_State *L) {
    double m = p_lua_tonumber(L, 1), port = p_lua_tonumber(L, 2);
    p_lua_pushnumber(L, isfinite(m) && floor(m) == m && m >= -1 && m <= GATE_LOOKAHEAD_MAX &&
                                isfinite(port) && floor(port) == port && port >= 0 && port <= 65534 &&
                                (m >= 0 || !port) && peer_links_configure((int)m, used) &&
                                peer_nat_configure((unsigned)port, used));
    return 1;
}
/* The credential is "x4c1:<relay key>:<slot psk>", after gate.wire(3, N) and gate.lookahead. */
static int lua_wire_crypto(lua_State *L) {
    size_t length = 0;
    const char *credential = p_lua_tolstring(L, 1, &length);
    p_lua_pushnumber(L, credential && wcg_configure(credential, length));
    return 1;
}

/* ---- Status ---- */

/* The relay's last NGSYNC (core/net/sync_view.h) as text, nil before the first; presentation only. */
static int lua_sync_view(lua_State *L) {
    char out[SYNC_VIEW_TEXT_MAX + 96];
    int n = sync_view_status(out, sizeof(out));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_lookahead_status(lua_State *L) {
    char out[192];
    int n = lookahead_status(out, sizeof(out));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_peer_status(lua_State *L) {
    char out[512];
    int n = peer_status(out, sizeof(out));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_wire_crypto_status(lua_State *L) {
    char out[512];
    int n = wcg_status(out, sizeof(out));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "core/gate_lua_wire/rust_check.h"
#endif
#else
#include "core/gate_lua_wire/rust.h"
#endif
