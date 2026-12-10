/* Join part: PORD, the joiner's drop of queued Path orders. Included by session/join/join.h only. */

/* ---- PORD: the joiner's queued Path orders ---- */

/* native_gate_join_porders: the pathing manager keeps a list of queued Path orders that the frame's dispatch
 * swaps out under its lock and runs, each order with the Agent its key names. A load queues orders that the
 * session's frame T ran long before. The capture counts the session's list (status pord_s=), the admission's
 * end the joiner's (pord=). With the option the joiner empties its list under the lock and destroys every
 * order (pord=on:count:dropped:classes, the four commonest order vtables as RVAs with their counts). */
#define JOIN_PORD_MANAGER 0x6cf21c8u
#define JOIN_PORD_LIST 0xb8u
#define JOIN_PORD_LOCK 0x90u
#define JOIN_PORD_LOCK_IAT 0x1bc1408u /* the two imports the dispatch brackets its swap with */
#define JOIN_PORD_UNLOCK_IAT 0x1bc1410u
#ifndef X4MP_RUST_JOIN /* PORD's C; Rust: src/native/rust/engine (the numbers above: both builds) */
static int join_pord_on;
static uint64_t join_pord_count, join_pord_dropped; /* the saver's count: session/join/join_world.h */
static uint32_t join_pord_vt[4], join_pord_vtn[4];
static void join_pord_classes(uint32_t vt, uint32_t *v, uint32_t *n) {
    unsigned k = 0;
    while (k < 4 && v[k] && v[k] != vt) {
        ++k;
    }
    if (k < 4) {
        if (!v[k]) {
            v[k] = vt;
        }
        ++n[k];
    }
}
/* The list's orders counted by class, and with drop taken out of the manager: the count, -1 unreadable. */
static int64_t join_pord_walk(int drop, uint32_t *v, uint32_t *n) {
    unsigned char *m = NULL, *sentinel = NULL, *node = NULL;
    uint64_t size = 0;
    memset(v, 0, 4 * sizeof(*v));
    memset(n, 0, 4 * sizeof(*n));
    if (!join_read(X4P(JOIN_PORD_MANAGER), &m, 8) || !m || !join_read(m + JOIN_PORD_LIST, &sentinel, 8) ||
        !sentinel || !join_read(m + JOIN_PORD_LIST + 8, &size, 8) || size > 100000u) {
        return -1;
    }
    void (*lock)(void *) = NULL, (*unlock)(void *) = NULL;
    if (drop && (!join_read(X4P(JOIN_PORD_LOCK_IAT), &lock, 8) ||
                 !join_read(X4P(JOIN_PORD_UNLOCK_IAT), &unlock, 8) || !lock || !unlock)) {
        return -1;
    }
    if (drop) {
        lock(m + JOIN_PORD_LOCK);
    }
    if (!join_read(sentinel, &node, 8)) {
        if (drop) {
            unlock(m + JOIN_PORD_LOCK);
        }
        return -1;
    }
    unsigned char *first = node;
    if (drop && node != sentinel) {
        *(unsigned char **)sentinel = sentinel;
        *(unsigned char **)(sentinel + 8) = sentinel;
        *(uint64_t *)(m + JOIN_PORD_LIST + 8) = 0;
    }
    if (drop) {
        unlock(m + JOIN_PORD_LOCK);
    }
    int64_t count = 0;
    for (node = first; node && node != sentinel && count < 100000; count++) {
        unsigned char *order = NULL, *next = NULL;
        uintptr_t vt = 0;
        if (!join_read(node, &next, 8) || !join_read(node + 0x18, &order, 8)) {
            break;
        }
        if (order && join_read(order, &vt, 8) && vt > (uintptr_t)image) {
            join_pord_classes((uint32_t)(X4R(vt)), v, n);
        }
        if (drop && order) {
            ((void (*)(void *, int))(*(void ***)order)[0])(order, 1);
            ++join_pord_dropped;
        }
        node = next;
    }
    return count;
}
static void join_pord_text(char *out, size_t cap, const uint32_t *v, const uint32_t *n) {
    size_t at = 0;
    out[0] = 0;
    for (unsigned k = 0; k < 4 && v[k] && at + 24 < cap; k++) {
        at += (size_t)snprintf(out + at, cap - at, "%s%x=%u", k ? "," : "", v[k], n[k]);
    }
    if (!at) {
        snprintf(out, cap, "-");
    }
}
#endif
