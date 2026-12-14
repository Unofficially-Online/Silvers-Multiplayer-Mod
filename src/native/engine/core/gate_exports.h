/* Gate exports: the gate's C API (x4gate_start, wire, lookahead, report, poll, stop).
 * The Lua methods and the tests drive the gate through it; it is also exported from the DLL.
 * Shared by the Windows and the Linux gate; GATE_EXPORT is each platform's export attribute.
 * Limits: wire and lookahead only before the start; after a UI reload only the same values return 1.
 * History: docs/native/history/gate_exports.md */

#ifndef X4MP_RUST_GATE_EXPORTS /* the C module; Rust: src/native/rust/engine */
/* Entry points (the UI thread).
 *   x4gate_start(slot, port, token, timeout, digest)   lua_start, tests: start_gate without the boot
 *   x4gate_wire(version, clients)     gate.wire: protocol 2 (two clients) or 3 (2..GATE_CLIENTS_MAX)
 *   x4gate_lookahead(k)               gate.lookahead: protocol 4's window (0..GATE_LOOKAHEAD_MAX)
 *   x4gate_report(tick, hash)         gate.report: seals this tick's digest
 *   x4gate_poll(&stats)               gate.poll: a copy of gate_stats
 *   x4gate_stop()                     gate.stop: finish(1); 1 when X4's code was restored
 * Needs start_gate, finish, accept_ui and the session state above this file. */

/* ---- Start ---- */

GATE_EXPORT int x4gate_start(unsigned slot, unsigned port, const char *token, unsigned timeout,
                             const char *initial_digest) {
    return start_gate(slot, port, token, timeout, initial_digest, 0);
}

/* ---- Wire configuration (before the start; a reloaded UI may repeat it) ---- */

GATE_EXPORT int x4gate_wire(unsigned version, unsigned clients) {
    int valid =
            (version == 2 && clients == 2) || (version == 3 && clients >= 2 && clients <= GATE_CLIENTS_MAX);
    if (used) {
        return valid && version == wire_version && clients == wire_clients;
    }
    if (!valid) {
        return 0;
    }
    if (version != 3) {
        wire_lookahead = 0;
    }
#ifdef LOCKSTEP_ADAPTIVE
    if (version != 3) {
        wire_adaptive = 0;
    }
#endif
    wire_version = version;
    wire_clients = clients;
    return 1;
}
/* Protocol 4's window k (0 keeps protocol 3), after x4gate_wire(3, N). */
GATE_EXPORT int x4gate_lookahead(unsigned k) {
    int valid = wire_version == 3 && k <= GATE_LOOKAHEAD_MAX;
#ifdef LOCKSTEP_ADAPTIVE
    /* A fixed window replaces protocol 5 before the start; afterwards it never matches it. */
    if (used && wire_adaptive) {
        return 0;
    }
    if (valid && !used) {
        wire_adaptive = 0;
    }
#endif
    if (used) {
        return valid && k == wire_lookahead;
    }
    if (!valid) {
        return 0;
    }
    wire_lookahead = k;
    return 1;
}

/* ---- Per-tick report and poll, stop ---- */

GATE_EXPORT int x4gate_report(uint64_t tick, const char *hash) {
    if (!stats.active || !accept_ui() || tick != stats.issued || !valid_hex(hash, 64)) {
        return 0;
    }
    if (stats.report_tick == tick) {
        return !strcmp(hash, digest);
    }
    strcpy(digest, hash);
    stats.report_tick = tick;
    return 1;
}
GATE_EXPORT int x4gate_poll(gate_stats *out) {
    if (!out || !accept_ui()) {
        return 0;
    }
    *out = stats;
    return 1;
}
GATE_EXPORT int x4gate_stop(void) {
    if (GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    finish(1);
    return stats.restored != 0;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "core/gate_exports/rust_check.h"
#endif
#else
#include "core/gate_exports/rust.h"
#endif
