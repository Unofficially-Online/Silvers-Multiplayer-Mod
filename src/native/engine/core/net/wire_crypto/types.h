/* Wire crypto, part: the system and Monocypher headers, the sizes, the channels and the records C callers
 * hold (keys, streams, the client's handshake state); it defines no variable and no function. Included by
 * core/net/wire_crypto.h, and by wire_crypto/rust.h when the module is Rust. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "monocypher.h"
#include "monocypher-ed25519.h"

/* ---- Sizes and channels ---- */

#define WC_KEY 32u
#define WC_SID 16u /* session id: the 16 bytes of the session token */
#define WC_SIG 64u
#define WC_HEADER 16u
#define WC_TAG 16u
#define WC_OVERHEAD (WC_HEADER + WC_TAG) /* bytes a sealed datagram adds */
#define WC_PLAIN_MAX 8192u
#define WC_SLOTS_MAX 8u
#define WC_LOOKAHEAD_MAX 8u
#define WC_BLOB_MAX 240u /* GATE_BLOB_HEX_MAX/2 */
#define WC_WINDOW 1024u /* replay window, in counters */
#define WC_EPOCH_SHIFT 16u /* subkey epoch = counter >> 16 */
#define WC_HELLO 88u
#define WC_WELCOME 104u
#define WC_RECORD_HEAD 46u
#define WC_RECORD_MAX (WC_RECORD_HEAD + WC_BLOB_MAX)
#define WC_PERMIT_MESSAGE 84u
#define WC_PEER_HEAD 14u /* slot clients lookahead 0 tick(8) length(2) */
#define WC_PEER_MAX (WC_OVERHEAD + WC_PEER_HEAD + WC_BLOB_MAX + WC_SIG)
#define WC_NO_SOURCE UINT64_MAX
#define WC_RELAY 0u
#define WC_EVERYONE 0xffu
enum {
    WC_C2R = 1,
    WC_R2C = 2,
    WC_PEER = 3
};

/* ---- Keys and sealed datagrams ---- */

typedef struct {
    uint8_t base[WC_KEY];
    uint8_t channel, sender, receiver, generation;
    unsigned epoch_shift;
} wc_key;
typedef struct {
    wc_key k;
    uint64_t next;
} wc_tx;
typedef struct {
    wc_key k;
    uint64_t top;
    int any;
    uint64_t bits[WC_WINDOW / 64];
    uint64_t opened, forged, replayed;
} wc_rx;

/* ---- Handshake: the player's state ---- */

typedef struct {
    uint8_t sid[WC_SID], psk[WC_KEY], relay_pk[WC_KEY];
    uint8_t x_secret[32], sign_sk[64], sign_pk[WC_KEY];
    uint8_t hello[WC_HELLO];
    uint8_t slot, clients, lookahead, state; /* state 1: HELLO made, 2: established */
} wc_client;

/* ---- Relay credentials in a player's configuration ---- */

#define WC_CREDENTIAL_LENGTH 134u
