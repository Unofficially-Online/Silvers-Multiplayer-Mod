/* Peer links, kept C part: the NAT traversal module (the nat.h core on the peer socket) and gate.peer_links'
 * rendezvous port. Included by core/net/peer.h at this spot, and at the end of peer/rust.h when the module
 * is Rust. */
/* ---- NAT traversal: the real module ---- */

/* The core runs on the peer socket itself: hole punching needs the socket whose mapping the rendezvous saw.
 * Datagrams starting NGNAT| are the core's. A slot's route is the core's DIRECT path; RELAY means its records
 * come only with the permits. Without P the stub routes to the addresses the relay saw (NGPADDR). */
static nat_addr peer_nat_addr(const struct sockaddr_in *a) {
    nat_addr n;
    n.ip = ntohl(a->sin_addr.s_addr);
    n.port = ntohs(a->sin_port);
    return n;
}
static void peer_traversal_send(void *context, nat_addr to, const char *data, size_t length) {
    (void)context;
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(to.ip);
    a.sin_port = htons(to.port);
    peer_send(&a, data, length);
}
/* Once the peer socket is open: the rendezvous at the relay's address; the LAN candidate is this host's
 * address toward the relay with the peer socket's port. A refused start leaves the core closed: all RELAY. */
static void peer_traversal_start(void) {
    if (peer_traversal_started || peer_socket == INVALID_SOCKET) {
        return;
    }
    peer_traversal_started = 1;
    nat_config c;
    nat_config_defaults(&c);
    c.slot = stats.slot;
    c.clients = wire_clients;
    memcpy(c.token, secret, 32);
    c.token[32] = 0;
    nat_addr relay = peer_nat_addr(&peer_relay);
    c.server[0].ip = c.server[1].ip = relay.ip;
    c.server[0].port = (uint16_t)peer_rendezvous;
    c.server[1].port = (uint16_t)(peer_rendezvous + 1u);
    c.allow_loopback = nat_ip_loopback(relay.ip);
    struct sockaddr_in local, bound;
    peer_socklen size = sizeof(bound);
    memset(&local, 0, sizeof(local));
    memset(&bound, 0, sizeof(bound));
    if (!getsockname(peer_socket, (struct sockaddr *)&bound, &size)) {
        size = sizeof(local);
        if (!getsockname(connection, (struct sockaddr *)&local, &size) && local.sin_addr.s_addr) {
            c.lan.ip = ntohl(local.sin_addr.s_addr);
            c.lan.port = ntohs(bound.sin_port);
        }
    }
    if (!gate_crypto_random(c.instance, 8) || nat_core_init(&peer_traversal, &c)) {
        memset(&peer_traversal, 0, sizeof(peer_traversal));
        peer_traversal.closed = 1;
    }
}
static unsigned peer_traversal_port(void) {
    return 0;
}
static int peer_traversal_route(SOCKET sock, unsigned slot, const struct sockaddr_in *advertised,
                                struct sockaddr_in *route) {
    (void)sock;
    (void)advertised;
    nat_addr path;
    memset(&path, 0, sizeof(path));
    int decided = nat_core_path(&peer_traversal, slot, &path, NULL);
    if (decided == NAT_PATH_PENDING) {
        return -1;
    }
    if (decided != NAT_PATH_DIRECT) {
        return 0;
    }
    memset(route, 0, sizeof(*route));
    route->sin_family = AF_INET;
    route->sin_addr.s_addr = htonl(path.ip);
    route->sin_port = htons(path.port);
    return 1;
}
static int peer_traversal_datagram(SOCKET sock, const struct sockaddr_in *from, const char *data,
                                   size_t length) {
    (void)sock;
    return nat_core_input(&peer_traversal, GetTickCount64(), peer_nat_addr(from), data, length,
                          peer_traversal_send, NULL);
}
static const peer_nat_api peer_nat_traversal = {"traversal", peer_traversal_port, peer_traversal_route,
                                                peer_traversal_datagram};
/* Every poll: the core's timers (rendezvous, probes, keep-alives), from the moment the peer socket exists. */
static void peer_traversal_service(ULONGLONG now) {
    if (peer_nat != &peer_nat_traversal || peer_socket == INVALID_SOCKET) {
        return;
    }
    peer_traversal_start();
    nat_core_poll(&peer_traversal, now, peer_traversal_send, NULL);
}
/* gate.peer_links(m, P): P = 0 (the stub) or 1024..65534; once started only the identical P. */
static int peer_nat_configure(unsigned port, int started) {
    int valid = !port || (port >= 1024u && port <= 65534u);
    if (started) {
        return valid && port == peer_rendezvous;
    }
    if (!valid) {
        return 0;
    }
    peer_rendezvous = port;
    peer_nat = port ? &peer_nat_traversal : &peer_nat_stub;
    return 1;
}
