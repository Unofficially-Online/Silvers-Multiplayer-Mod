/* Lookahead, part: the window's sizes, stop reasons and record types; it defines no variable and no function.
 * Included first by core/net/lookahead.h, and by lookahead/rust.h when the module is Rust; then (Rust only)
 * the neighbours lookahead.h holds inside it, as the C module includes them after lookahead_decimal. */

/* ---- Window and stop reasons ---- */

/* the reports and permits of a window: k, with forwarding k+m */
#define LOOKAHEAD_RING (GATE_FORWARD_MAX + 1u)
#define LOOKAHEAD_STOP_AHEAD 102u /* a permit beyond the window, or for a tick without proposals */
#define LOOKAHEAD_STOP_CONFLICT 103u /* two different permits for one tick */
#define LOOKAHEAD_RESEND_MS 100u
#define LOOKAHEAD_STOP_DROPPED 193u /* this client was dropped (the protocol 5 number, ADAPT_STOP_DROPPED) */
typedef struct {
    uint64_t tick;
    ULONGLONG sent;
    size_t length;
    int used;
    char packet[GATE_STATE_MAX];
    char blob[GATE_BLOB_HEX_MAX + 1];
} lookahead_report;
typedef struct {
    uint64_t tick;
    int used;
    unsigned mask;
    char blobs[GATE_CLIENTS_MAX][GATE_BLOB_HEX_MAX + 1];
} lookahead_permit;
/* A new report goes out with the LOOKAHEAD_REDUNDANT reports before it: a lost datagram costs no resend wait.
 * The copies leave the resend timer alone; the relay keeps the first copy and checks the others equal. */
#define LOOKAHEAD_REDUNDANT 1u

#ifdef X4MP_RUST_LOOKAHEAD
/* peer.h reads the canonical decimal (rust.h defines it) */
static size_t lookahead_decimal(const char *s, size_t n, uint64_t *out);
#include "core/net/lookahead/neighbours.h"
#endif
