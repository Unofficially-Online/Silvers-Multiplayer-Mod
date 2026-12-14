/* Peer links, kept C part: the stub NAT and crypto modules and the module pointers tests replace (C
 * function tables). Included by core/net/peer.h at this spot, and at the end of peer/rust.h when the
 * module is Rust. */
static unsigned peer_stub_port(void) {
    return 0;
}
static int peer_stub_route(SOCKET sock, unsigned slot, const struct sockaddr_in *advertised,
                           struct sockaddr_in *route) {
    (void)sock;
    (void)slot;
    *route = *advertised;
    return 1;
}
static int peer_stub_datagram(SOCKET sock, const struct sockaddr_in *from, const char *data, size_t length) {
    (void)sock;
    (void)from;
    (void)data;
    (void)length;
    return 0;
}
static size_t peer_stub_copy(const char *in, size_t length, char *out, size_t capacity) {
    if (!in || length >= capacity) {
        return 0;
    }
    memcpy(out, in, length);
    out[length] = 0;
    return length;
}
static int peer_stub_sign(const char *record, size_t length, char *signature, size_t capacity) {
    (void)record;
    (void)length;
    if (!capacity) {
        return 0;
    }
    signature[0] = 0;
    return 1;
}
static int peer_stub_verify(unsigned slot, const char *record, size_t length, const char *signature,
                            size_t signature_length) {
    (void)slot;
    (void)record;
    (void)length;
    (void)signature;
    return signature_length == 0;
}
/* The stubs reach every advertised address and neither encrypt nor sign: a forged record
 * can then stop a session (the permit check), but never be applied unnoticed. */
static const peer_nat_api peer_nat_stub = {"stub", peer_stub_port, peer_stub_route, peer_stub_datagram};
static const peer_crypto_api peer_crypto_stub = {"stub", peer_stub_copy, peer_stub_copy, peer_stub_sign,
                                                 peer_stub_verify};
static const peer_nat_api *peer_nat = &peer_nat_stub;
static const peer_crypto_api *peer_crypto = &peer_crypto_stub;
