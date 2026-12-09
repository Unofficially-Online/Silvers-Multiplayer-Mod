/* Wire crypto (gate), part: the wire crypto it builds on, its stop reasons and the record of its state (C
 * neighbours and tests read the fields); it defines no variable and no function. Included first by
 * core/net/wire_crypto_gate.h, and by wire_crypto_gate/rust.h when the module is Rust. */
#include "core/net/wire_crypto.h"
#define WCG_STOP_INVALID 106u
#define WCG_STOP_HANDSHAKE 107u
#define WCG_RING (GATE_LOOKAHEAD_MAX + 1u)

/* ---- State record ---- */

typedef struct {
    int armed, established, keyed;
    unsigned stop;
    uint8_t sid[WC_SID], relay_pk[WC_KEY], psk[WC_KEY], credential[32], group[WC_KEY],
            roster[WC_SLOTS_MAX][WC_KEY], fingerprint[16];
    wc_client hs;
    wc_tx tx;
    wc_rx rx;
    uint64_t verified_tick[WCG_RING];
    int verified_used[WCG_RING];
    uint8_t verified_hash[WCG_RING][32];
    uint64_t hellos, keyreqs, reports, permits, cached, records, dropped, sign_us, verify_us, establish_ms;
} wcg_state;
