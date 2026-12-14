/* NAT, part: the sizes, kinds, name tables and records (the caller owns every record); it defines no
 * function. Included first by core/net/nat.h, and by nat/rust.h when the module is Rust. */

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* ---- Sizes, kinds and the configuration ---- */

#define NAT_PEERS_MAX 8u           /* slots 1..8, GATE_CLIENTS_MAX */
#define NAT_CANDIDATES_MAX 6u
#define NAT_REQUEST_MIN 256u       /* rendezvous requests are padded to this; replies are never larger */
#define NAT_DATAGRAM_MAX 512u
#define NAT_FIELDS_MAX 20u
#define NAT_NONCES 32u             /* outstanding probe nonces per peer (round trip measurement) */
#define NAT_SEEN 32u               /* received probe nonces per peer (replay refusal) */
#define NAT_VALID 4u               /* addresses that delivered authenticated messages per peer */

typedef struct {
    uint32_t ip;
    uint16_t port;
} nat_addr;   /* host byte order; ip 0 = none */
typedef void (*nat_send_fn)(void *context, nat_addr to, const char *data, size_t length);

enum {
    NAT_PATH_PENDING = 0,
    NAT_PATH_DIRECT = 1,
    NAT_PATH_RELAY = 2
};
enum {
    NAT_MAP_UNKNOWN = 0,
    NAT_MAP_OPEN = 1,
    NAT_MAP_EIM = 2,
    NAT_MAP_EDM = 3
};
enum {
    NAT_FILTER_UNKNOWN = 0,
    NAT_FILTER_OPEN = 1,
    NAT_FILTER_PORT = 2
};
/* Candidate kinds in rising preference. */
enum {
    NAT_CAND_PRFLX = 1,
    NAT_CAND_PUBLIC = 2,
    NAT_CAND_MAPPED = 3,
    NAT_CAND_LAN = 4
};
enum {
    NAT_PEER_OFF = 0,
    NAT_PEER_ASKING,
    NAT_PEER_PROBING,
    NAT_PEER_DIRECT,
    NAT_PEER_RELAY
};

static const char *const nat_mapping_names[] = {"unknown", "open", "eim", "edm"};
static const char *const nat_filter_names[] = {"unknown", "open", "port"};

typedef struct {
    unsigned slot, clients;          /* own slot 1..clients, clients 2..8 */
    char token[33];                 /* the session token (32 lowercase hex); keys the rendezvous MAC */
    unsigned char instance[8];      /* random per process start (the caller's OS random source) */
    nat_addr server[2];             /* the relay's rendezvous ports P and P+1 */
    nat_addr lan;                   /* own local address:port of the link socket, or none */
    nat_addr mapped;                /* external address:port from PCP/NAT-PMP/UPnP, or none */
    unsigned want;                  /* bit k: find a path to slot k (0: every other slot) */
    int share_lan; /* publish lan; the relay passes it only to peers with the same public IP */
    int allow_loopback; /* tests only: 127/8 candidates */
    uint32_t hello_ms, classify_ms, ask_ms, ask_timeout_ms, probe_ms, punch_ms, upgrade_ms, keepalive_ms,
            keepalive_fast_ms, dead_ms, retry_ms, refresh_ms;
    unsigned attempts_max;
} nat_config;

typedef struct {
    nat_addr addr;
    unsigned kind;
    int confirmed;
} nat_candidate;

typedef struct {
    unsigned state, attempts, mapping, filter, ncand, nvalid;
    int decided, keyed, selected;
    uint64_t ask_since, next_ask, punch_until, next_probe, upgrade_until, last_heard, next_keepalive,
            retry_at, direct_since;
    unsigned char instance[8], key[16];
    nat_candidate cand[NAT_CANDIDATES_MAX];
    nat_addr path, valid[NAT_VALID];
    struct {
        uint64_t nonce, sent;
    } out[NAT_NONCES];
    uint64_t seen[NAT_SEEN];
    unsigned out_next, seen_next, nvalid_next;
    uint32_t rtt_ms;
    uint64_t probes_sent, acks_received, paths_lost;
    const char *reason;
} nat_peer;

typedef struct {
    nat_config cfg;
    char instance_hex[17];
    unsigned char rkey[32];
    uint64_t seq, nonce_counter, start_ms, next_hello, classify_until, final_hello_seq;
    nat_addr seen[2];
    int seen_ok[2], ftest_ok, alt_contacted, classified, registered, closed, started;
    unsigned mapping, filter;
    nat_peer peer[NAT_PEERS_MAX + 1];
} nat_core;

/* NGNAT|1|TYPE|...|mac; mac = the first 16 bytes of HMAC-SHA256(key, everything before "|mac"). */
typedef struct {
    char data[NAT_DATAGRAM_MAX + 1];
    size_t length;
    int bad;
} nat_msg;
typedef struct {
    char buffer[NAT_DATAGRAM_MAX + 1];
    char *f[NAT_FIELDS_MAX];
    unsigned n;
} nat_fields;
