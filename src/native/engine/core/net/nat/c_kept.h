/* NAT, kept C part: nat_wanted, nat_core_reason and nat_core_describe (a log line the tool and the
 * status-dump test read, also of records that are not a core). Included by core/net/nat.h at this spot,
 * and by nat/rust.h. */
static inline int nat_wanted(const nat_core *n, unsigned k) {
    return k >= 1 && k <= n->cfg.clients && (n->cfg.want >> k & 1u);
}
static inline const char *nat_core_reason(const nat_core *n, unsigned k) {
    if (n->closed) {
        return "closed";
    }
    if (!nat_wanted(n, k)) {
        return "not_wanted";
    }
    return n->peer[k].reason ? n->peer[k].reason : "pending";
}
/* One line for logs: own classification and every wanted peer's state. */
static inline int nat_core_describe(const nat_core *n, char *out, size_t capacity) {
    static const char *const states[] = {"off", "asking", "probing", "direct", "relay"};
    char a[24], b[24];
    nat_addr_format(n->seen[0], a, sizeof(a));
    nat_addr_format(n->seen[1], b, sizeof(b));
    size_t used = (size_t)snprintf(
            out, capacity, "slot=%u mapping=%s filter=%s public=%s alt=%s registered=%d", n->cfg.slot,
            nat_mapping_names[n->mapping], nat_filter_names[n->filter], a, b, n->registered);
    for (unsigned k = 1; k <= n->cfg.clients && used < capacity; k++) {
        if (!nat_wanted(n, k)) {
            continue;
        }
        const nat_peer *p = &n->peer[k];
        nat_addr_format(p->state == NAT_PEER_DIRECT ? p->path : (nat_addr){0, 0}, a, sizeof(a));
        used += (size_t)snprintf(out + used, capacity - used, " peer%u=%s/%s/%s/rtt%u", k, states[p->state],
                                 nat_core_reason(n, k), a, (unsigned)p->rtt_ms);
    }
    return (int)used;
}
