/* Wire: parsing of the relay's permits, and the wire's size limits.
 * A permit carries every client's sealed input for a tick; these functions check it and copy the inputs out.
 * Protocol 2 has two 8-hex commands; protocol 3 and later carry one opaque blob per client, 2..8 clients.
 * Always on: every permit goes through here; sessions run protocol 4 or 5, which use the protocol 3 blobs.
 * Limits: blobs are opaque here, their meaning is the adapter's; a changed own proposal fails closed.
 * History: docs/native/history/wire.md */

/* Entry points (main thread, the gate's permit wait, unless named). Included first in core/gate.c and by
 * wire-only test units, so it uses no gate globals.
 *   gate_permit_inputs(reply, prefix, slot, proposal, a, b)   protocol 2: core/gate.c, the Linux gate
 *   gate_permit_blobs(reply, length, prefix, slot, clients, proposal, blobs)
 *                                     protocol 3 and later: core/gate.c, lookahead.h, adaptive.h
 *   gate_command_valid(s)             gate.report (core/gate_lua_wire.h, UI thread)
 *   gate_blob_span(s, n), gate_blob_valid(s, n)
 *                                     core/gate_lua_wire.h, lookahead.h, adaptive.h, peer.h,
 *                                     wire_crypto_gate.h
 *   gate_proposal_any                 session/join/join.h join_own: a joiner's slot before its handover */

/* Switches: none here; gate.wire chooses the protocol.
 * Stop 56 (core/gate.c, lookahead.h, adaptive.h): the relay returned a different own proposal. */

/* ---- Protocol 2 commands ---- */

/* Command meaning and ownership are checked by the fixture adapter. */
static int gate_command_valid(const char *s) {
    if (!s) {
        return 0;
    }
    for (unsigned i = 0; i < 8; i++) {
        if (!s[i] || !((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) {
            return 0;
        }
    }
    return s[8] == 0;
}
static int gate_permit_inputs(const char *reply, const char *prefix, unsigned slot, const char *proposal,
                              char first[9], char second[9]) {
    size_t n = strlen(prefix);
    if (strncmp(reply, prefix, n) || strlen(reply) != n + 18 || reply[n] != '|' || reply[n + 9] != '|') {
        return 0;
    }
    char a[9], b[9];
    memcpy(a, reply + n + 1, 8);
    a[8] = 0;
    memcpy(b, reply + n + 10, 8);
    b[8] = 0;
    if (!gate_command_valid(a) || !gate_command_valid(b) || slot < 1 || slot > 2) {
        return 0;
    }
    if (strcmp(slot == 1 ? a : b, proposal)) {
        return -1;
    }
    memcpy(first, a, 9);
    memcpy(second, b, 9);
    return 1;
}

/* ---- Protocol 3 blobs and limits ---- */

/* One proposal per client and frame: 0..480 lowercase hex characters, whole bytes. Limits as in the relay.
 * Inline: wire-only test units include this header without using protocol 3. */
#define GATE_CLIENTS_MAX 8u
#define GATE_BLOB_HEX_MAX 480u
#define GATE_STATE_MAX 1024u  /* NGSTATE with a maximal blob is at most 649 bytes */
#define GATE_PERMIT_MAX 8192u /* NGGO for eight maximal blobs is at most 3,912 bytes */
/* Protocol 4 (core/net/lookahead.h): the widest permit window in ticks; LOOKAHEAD_MAX in the relay. */
#define GATE_LOOKAHEAD_MAX 8u
/* Relay forwarding (adaptive.h): the widest window k+m on forwarded copies; the relay's FORWARD_MAX. */
#define GATE_FORWARD_MAX 16u
static inline int gate_blob_span(const char *s, size_t n) {
    if (!s || n > GATE_BLOB_HEX_MAX || n % 2) {
        return 0;
    }
    for (size_t i = 0; i < n; i++) {
        if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) {
            return 0;
        }
    }
    return 1;
}
static inline int gate_blob_valid(const char *s, size_t n) {
    return gate_blob_span(s, n) && s[n] == 0;
}

/* ---- Protocol 3 permits ---- */

/* Passed as the proposal, it skips the own-slot comparison: a joiner's early permits carry a stand-in.
 * Writable, so that no compiler merges it with an empty literal; a real empty proposal is still compared. */
static char gate_proposal_any[1];
/* The relay returns every client's sealed proposal in slot order, so every client applies the same blobs.
 * 1: every slot's blob copied; 0: not this permit or malformed, nothing copied; -1: another own proposal. */
static inline int gate_permit_blobs(const char *reply, size_t length, const char *prefix, unsigned slot,
                                    unsigned clients, const char *proposal,
                                    char blobs[][GATE_BLOB_HEX_MAX + 1]) {
    size_t n = strlen(prefix), at = n, start[GATE_CLIENTS_MAX], size[GATE_CLIENTS_MAX];
    if (!reply || !proposal || clients < 2 || clients > GATE_CLIENTS_MAX || slot < 1 || slot > clients ||
        length >= GATE_PERMIT_MAX || length < n || memcmp(reply, prefix, n)) {
        return 0;
    }
    for (unsigned i = 0; i < clients; i++) {
        if (at >= length || reply[at] != '|') {
            return 0;
        }
        start[i] = ++at;
        while (at < length && reply[at] != '|') {
            ++at;
        }
        size[i] = at - start[i];
        if (!gate_blob_span(reply + start[i], size[i])) {
            return 0;
        }
    }
    if (at != length) {
        return 0;
    }
    if (proposal != gate_proposal_any &&
        (size[slot - 1] != strlen(proposal) || memcmp(reply + start[slot - 1], proposal, size[slot - 1]))) {
        return -1;
    }
    for (unsigned i = 0; i < clients; i++) {
        memcpy(blobs[i], reply + start[i], size[i]);
        blobs[i][size[i]] = 0;
    }
    return 1;
}
