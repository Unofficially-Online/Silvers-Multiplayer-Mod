/* Sync view: the relay's once-a-second verdict, kept for the session page and the in-game box.
 * The relay sends the last tick it compared, the mismatches, the first differing tick, digests, round trips.
 * Presentation only: nothing of the simulation, the wire or the permits reads it.
 * Turn on: the relay's --sync-status (the launcher adds it for protocols 4 and 5); native_gate_sync_view.
 * Limits: a missing or malformed datagram changes nothing; older gates ignore it as an unknown datagram.
 * History: docs/native/history/sync_view.md */

#ifndef X4MP_RUST_SYNC_VIEW /* the C module; Rust: src/native/rust/engine */
/* Entry points (main thread unless named).
 *   sync_view_receive(reply, length)   the receive loops of lookahead.h and adaptive.h: 1 when the
 *                                      datagram was this client's NGSYNC, taken or refused
 *   sync_view_status(out, capacity)    gate.sync_view() (core/gate_lua_wire.h, UI thread); 0 before one
 *   sync_view_reset()                  lookahead_reset at the gate start */

/* Switches: none in the gate. native_gate_sync_view (on with the protocol 3 wire) is the Lua page.
 * Needs: secret and stats.slot (core/gate.c). */

#include "core/net/sync_view/types.h"

/* ---- Datagram ---- */

static char sync_view_text[SYNC_VIEW_TEXT_MAX]; /* the fields after <slot>, as the relay sent them */
static uint64_t sync_view_count; /* NGSYNC datagrams taken */
static uint64_t sync_view_refused; /* ours, but too long or with other characters */
static ULONGLONG sync_view_at; /* GetTickCount64 of the last one taken */
/* NGSYNC|1|<token>|<slot>|<compared>|<mismatches>|<first>|<diverged>|<digests>|<rtt>|<k>|<pilot>[|<more>]
 * 1: the datagram was an NGSYNC of this client (taken or refused); 0: something else. */
static int sync_view_receive(const char *reply, size_t length) {
    char head[64];
    int n = snprintf(head, sizeof(head), "NGSYNC|1|%s|%u|", secret, stats.slot);
    if (!reply || n <= 0 || (size_t)n >= sizeof(head) || length <= (size_t)n ||
        memcmp(reply, head, (size_t)n)) {
        return 0;
    }
    size_t rest = length - (size_t)n;
    if (rest >= SYNC_VIEW_TEXT_MAX) {
        ++sync_view_refused;
        return 1;
    }
    for (size_t i = 0; i < rest; i++) {
        char c = reply[(size_t)n + i];
        if (!(c == '|' || c == ',' || c == ':' || c == '-' || (c >= '0' && c <= '9') ||
              (c >= 'a' && c <= 'f'))) {
            ++sync_view_refused;
            return 1;
        }
    }
    memcpy(sync_view_text, reply + n, rest);
    sync_view_text[rest] = 0;
    ++sync_view_count;
    sync_view_at = GetTickCount64();
    return 1;
}

/* ---- Status ---- */

/* "age_ms=<since the last> count=<taken> refused=<refused> view=<fields>", 0 before the first one. */
static int sync_view_status(char *out, size_t capacity) {
    if (!sync_view_count || !out || !capacity) {
        return 0;
    }
    ULONGLONG now = GetTickCount64();
    int n = snprintf(out, capacity, "age_ms=%llu count=%llu refused=%llu view=%s",
                     (unsigned long long)(now - sync_view_at), (unsigned long long)sync_view_count,
                     (unsigned long long)sync_view_refused, sync_view_text);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
static void sync_view_reset(void) {
    sync_view_text[0] = 0;
    sync_view_count = sync_view_refused = 0;
    sync_view_at = 0;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "core/net/sync_view/rust_check.h"
#endif
#else
#include "core/net/sync_view/rust.h"
#endif
