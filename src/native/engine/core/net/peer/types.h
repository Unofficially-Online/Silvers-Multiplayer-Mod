/* Peer links, part: the version, the ring, the stop reasons, the link states, the NAT and crypto module
 * interfaces and one apply tick's record set; it defines no variable and no function. Included first by
 * core/net/peer.h, and by peer/rust.h when the module is Rust. */
#ifndef _WIN32
#include <sys/select.h>
typedef socklen_t peer_socklen;
#else
typedef int peer_socklen;
#endif
#include "core/net/nat.h" /* the NAT traversal core; the wire crypto comes with wire_crypto_gate.h */
#define PEER_VERSION 1u
#define PEER_RING 32u /* apply ticks; a live record is never more than 2k+m+3 <= 19 past F */
#define PEER_STOP_MISMATCH 104u /* a peer copy differs from the relay's permit (102, 103: lookahead) */
#define PEER_STOP_EQUIVOCATION 108u /* two different peer copies of one record (105 is the Linux gate's) */
#define PEER_DATAGRAM_MAX 2048u
#define PEER_SIGNATURE_HEX_MAX 256u
#define PEER_HELLO_MS 100u
enum {
    PEER_OFF,
    PEER_HELLO,
    PEER_ACTIVE,
    PEER_REFUSED,
    PEER_FAILED
};

/* ---- Interfaces ---- */

/* The stubs stay for sessions without the real modules, and for tests. The real ones are below:
 * peer_nat_traversal (gate.peer_links(m, P)) and the wire crypto records (gate.wire_crypto). */
typedef struct {
    const char *name;
    /* The port for the peer socket (0: any), asked once before it is bound; UPnP maps it first. */
    unsigned (*local_port)(void);
    /* After NGPADDR, every frame until decided: 1 = send slot's records to *route from sock;
     * 0 = unreachable, that slot's records come only with the relay's permits; -1 = still
     * punching. advertised = the address the relay saw for that player's peer socket. */
    int (*route)(SOCKET sock, unsigned slot, const struct sockaddr_in *advertised, struct sockaddr_in *route);
    /* A datagram on the peer socket that is neither a relay answer nor a routed peer's: 1 consumed. */
    int (*datagram)(SOCKET sock, const struct sockaddr_in *from, const char *data, size_t length);
} peer_nat_api;
typedef struct {
    const char *name;
    /* AEAD under the session key (the module owns nonces and framing): the sealed length in
     * out, 0 = do not send. */
    size_t (*seal)(const char *plain, size_t length, char *out, size_t capacity);
    /* The plain length in out (capacity leaves room for a terminating zero), 0 = not sealed
     * with the session key: the datagram is dropped, never fatal. */
    size_t (*open)(const char *sealed, size_t length, char *out, size_t capacity);
    /* This player's signature over record[0..length), lowercase hex, zero-terminated, at most
     * PEER_SIGNATURE_HEX_MAX characters: 1 ok, 0 = do not send. */
    int (*sign)(const char *record, size_t length, char *signature, size_t capacity);
    /* 1: signature[0..signature_length) is slot's (public key from the relay) over record. */
    int (*verify)(unsigned slot, const char *record, size_t length, const char *signature,
                  size_t signature_length);
} peer_crypto_api;

/* ---- Records ---- */

typedef struct {
    uint64_t tick;
    unsigned used, have, final, ran; /* have: bit slot-1 per record held */
    LONGLONG complete_us, permit_us; /* all N records held / the permit arrived */
    char blobs[GATE_CLIENTS_MAX][GATE_BLOB_HEX_MAX + 1];
} peer_entry;
