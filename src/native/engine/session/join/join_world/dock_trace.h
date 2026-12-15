/* Join world part: the waiting docking requests diagnostic (native_gate_join_dock_queues, default off). Included
 * by session/join/join_world.h only; live C in both builds (the Rust admission calls join_dq_start by import).
 *
 * Sample only containers with a waiting request at the boundary and the bays below them. A trace retains
 * portable keys and local IDs, never queue nodes or game pointers. Rows JOIN_AVDC_REMOVED (the path manager's
 * pending reference removals, when they changed), JOIN_AVDC_QUEUE (a list that changed), JOIN_AVDC_BAY (a bay
 * that changed), JOIN_AVDC_QSTAT (the first step, a lost read, step 512, the last step):
 *   join_dq_start(tick, mine)   join/saver.h at T on a session client, admit/world.h at the joiner's admission
 *   join_dq_step(tick)          join/saver.h join_boundary, every completed step up to JOIN_DQ_STEPS after */

typedef struct {
    uint64_t key, runtime;
} join_dock_id;
enum {
    JOIN_DQ_CONTAINERS = 24,
    JOIN_DQ_BAYS = 256,
    JOIN_DQ_REQUESTS = 8,
    JOIN_DQ_STEPS = 720,
    JOIN_DQ_REMOVED = 32
};
typedef struct {
    uint64_t ship, wanted, flags, selector;
} join_dq_request;
typedef struct {
    uint64_t count, keys[JOIN_DQ_REMOVED];
    unsigned seen, unknown, incomplete;
} join_dq_removals;
typedef struct {
    uint64_t count, traffic;
    join_dq_request first[JOIN_DQ_REQUESTS];
    unsigned seen, unknown, short_list;
} join_dq_line;
typedef struct {
    uint64_t until;
    uint32_t state;
    uint8_t flag, off;
} join_dq_bay;
typedef struct {
    join_dock_id id;
    join_dq_line queues[3];
} join_dq_container;
typedef struct {
    join_dock_id id;
    uint64_t owner;
    join_dq_bay last;
} join_dq_slot;
static int join_dq_on;
static struct {
    uint64_t base;
    unsigned owners, bays, truncated;
    join_dq_removals removed;
    join_dq_container owner[JOIN_DQ_CONTAINERS];
    join_dq_slot bay[JOIN_DQ_BAYS];
} join_dq;

/* Keep counts even if a list is longer than the sample or incomplete. The second word of each list is its
 * length, the first points at the sentinel. */
static int join_dq_read(const unsigned char *container, unsigned list, join_dq_line *q) {
    memset(q, 0, sizeof(*q));
    unsigned char *head = NULL, *node = NULL;
    if (!container || list >= 3 || !join_read(container + 0x998 + 16 * list, &head, 8) ||
        !join_read(container + 0x9a0 + 16 * list, &q->count, 8) ||
        !join_read(container + 0xa10, &q->traffic, 8)) {
        return 0;
    }
    if (!q->count) {
        return 1;
    }
    if (!head || !join_read(head, &node, 8)) {
        return 0;
    }
    while (q->seen < q->count && q->seen < JOIN_DQ_REQUESTS) {
        /* All three lists store a second component ID; the first list can name a bay here even when the
         * wanted dock is empty. */
        uint64_t ship, wanted, flags, selector;
        if (!node || node == head || !join_read(node + 0x10, &ship, 8) ||
            !join_read(node + 0x18, &flags, 8) || !join_read(node + 0x20, &wanted, 8) ||
            !join_read(node + 0x28, &selector, 8) || !join_read(node, &node, 8)) {
            q->short_list = 1;
            break;
        }
        join_dq_request *r = &q->first[q->seen++];
        r->ship = join_nav_key(ship);
        r->wanted = join_nav_key(wanted);
        r->flags = flags;
        r->selector = join_nav_key(selector);
        if ((ship && !r->ship) || (wanted && !r->wanted) || (selector && !r->selector)) {
            ++q->unknown;
        }
    }
    if (q->seen == q->count && node != head) {
        q->short_list = 1;
    }
    return 1;
}
static int join_dq_bay_read(const unsigned char *bay, join_dq_bay *s) {
    uintptr_t vt = 0;
    memset(s, 0, sizeof(*s));
    return bay && join_read(bay, &vt, 8) && vt == (uintptr_t)X4P(JOIN_BAYS_VT) &&
           join_read(bay + 0x368, &s->state, 4) && join_read(bay + JOIN_BAYF_FLAG, &s->flag, 1) &&
           join_read(bay + 0x2c5, &s->off, 1) && join_read(bay + 0x370, &s->until, 8);
}
static uint64_t join_dq_owner(unsigned char *bay) {
    for (unsigned depth = 0; depth < 8; depth++) {
        uint64_t id = 0;
        if (!join_read(bay + 0x70, &bay, 8) || !bay || !join_read(bay + 8, &id, 8)) {
            break;
        }
        for (unsigned i = 0; i < join_dq.owners; i++) {
            if (join_dq.owner[i].id.runtime == id) {
                return join_dq.owner[i].id.key;
            }
        }
    }
    return 0;
}
static int join_dq_format(char *out, size_t cap, uint64_t tick, uint64_t key, unsigned list,
                          const join_dq_line *q) {
    int n = snprintf(out, cap,
                     "[X4LAN] NATIVE_GATE JOIN_AVDC_QUEUE tick=%llu id=%llx list=%u count=%llu "
                     "traffic=%llx seen=%u unknown=%u short=%u requests=",
                     (unsigned long long)tick, (unsigned long long)key, list, (unsigned long long)q->count,
                     (unsigned long long)q->traffic, q->seen, q->unknown, q->short_list);
    for (unsigned i = 0; i < q->seen && i < JOIN_DQ_REQUESTS && n > 0 && (size_t)n < cap; i++) {
        const join_dq_request *r = &q->first[i];
        const int len = snprintf(out + n, cap - (size_t)n, "%s%llx/%llx/%llx/%llx", i ? "," : "",
                                 (unsigned long long)r->ship, (unsigned long long)r->wanted,
                                 (unsigned long long)r->flags, (unsigned long long)r->selector);
        if (len <= 0) {
            return 0;
        }
        n += len;
    }
    if (n <= 0 || (size_t)n + 2 >= cap) {
        return 0;
    }
    out[n++] = '\r';
    out[n++] = '\n';
    out[n] = 0;
    return n;
}
static unsigned char *join_dq_object(join_dock_id id) {
    unsigned char *o = join_object(id.runtime);
    return o && join_nav_key(id.runtime) == id.key ? o : NULL;
}
/* Applying Path orders can also drop active references to a carrier; that set is apart from the order list.
 * Sample it at the same boundaries as the dock queues (a change says nothing about insertions consumed
 * within a step). Keys sorted, independent of the tree's order. A partial walk, a repeated node or an
 * unstable root or count is refused. */
static int join_dq_read_removed(const unsigned char *manager, join_dq_removals *s) {
    const unsigned char *nodes[JOIN_DQ_REMOVED], *root, *check;
    uint64_t count;
    memset(s, 0, sizeof(*s));
    if (!manager || !join_read(manager + 0x118, &s->count, 8) || s->count > JOIN_DQ_REMOVED ||
        !join_read(manager + 0xf8, &root, 8) || (root == NULL) != (s->count == 0)) {
        return 0;
    }
    unsigned queued = 0;
    if (root) {
        nodes[queued++] = root;
    }
    while (s->seen < queued) {
        const unsigned char *node = nodes[s->seen], *children[2];
        uint64_t id;
        if (!join_read(node + 8, children, sizeof(children)) || !join_read(node + 0x20, &id, 8) || !id) {
            return 0;
        }
        for (unsigned j = 0; j < 2; j++) {
            if (!children[j]) {
                continue;
            }
            if (queued >= s->count) {
                return 0;
            }
            for (unsigned k = 0; k < queued; k++) {
                if (nodes[k] == children[j]) {
                    return 0;
                }
            }
            nodes[queued++] = children[j];
        }
        const uint64_t key = join_nav_key(id);
        if (!key) {
            ++s->unknown;
        }
        unsigned at = s->seen++;
        while (at && key < s->keys[at - 1]) {
            s->keys[at] = s->keys[at - 1];
            --at;
        }
        s->keys[at] = key;
    }
    return s->seen == s->count && join_read(manager + 0xf8, &check, 8) && root == check &&
           join_read(manager + 0x118, &count, 8) && count == s->count;
}
static void join_dq_note_removed(uint64_t tick, int initial) {
    join_dq_removals now;
    if (!join_dq_read_removed(join_path_manager(), &now)) {
        now.incomplete = 1;
    }
    if (!initial && !memcmp(&now, &join_dq.removed, sizeof(now))) {
        return;
    }
    join_dq.removed = now;
    char row[768];
    int n = snprintf(row, sizeof(row),
                     "[X4LAN] NATIVE_GATE JOIN_AVDC_REMOVED tick=%llu count=%llu seen=%u "
                     "unknown=%u incomplete=%u keys=",
                     (unsigned long long)tick, (unsigned long long)now.count, now.seen, now.unknown,
                     now.incomplete);
    for (unsigned i = 0; i < now.seen && n > 0 && (size_t)n < sizeof(row); i++) {
        const int len = snprintf(row + n, sizeof(row) - (size_t)n, "%s%llx", i ? "," : "",
                                 (unsigned long long)now.keys[i]);
        if (len <= 0) {
            return;
        }
        n += len;
    }
    if (n > 0 && (size_t)n + 2 < sizeof(row)) {
        row[n++] = '\r';
        row[n++] = '\n';
        crash_note_write(row, n);
    }
}
static void join_dq_rows(uint64_t tick, int initial) {
    unsigned lost = 0;
    join_dq_note_removed(tick, initial);
    for (unsigned i = 0; i < join_dq.owners; i++) {
        join_dq_container *c = &join_dq.owner[i];
        unsigned char *o = join_dq_object(c->id);
        if (!o || !join_stnw_kind(o)) {
            ++lost;
            continue;
        }
        for (unsigned list = 0; list < 3; list++) {
            join_dq_line q;
            if (!join_dq_read(o, list, &q)) {
                ++lost;
                continue;
            }
            if (!initial && !memcmp(&c->queues[list], &q, sizeof(q))) {
                continue;
            }
            c->queues[list] = q;
            char row[768];
            const int n = join_dq_format(row, sizeof(row), tick, c->id.key, list, &q);
            if (n) {
                crash_note_write(row, n);
            } else {
                ++lost;
            }
        }
    }
    for (unsigned i = 0; i < join_dq.bays; i++) {
        join_dq_slot *b = &join_dq.bay[i];
        join_dq_bay now;
        if (!join_dq_bay_read(join_dq_object(b->id), &now)) {
            ++lost;
            continue;
        }
        if (!initial && !memcmp(&b->last, &now, sizeof(now))) {
            continue;
        }
        b->last = now;
        char row[224];
        const int n = snprintf(row, sizeof(row),
                               "[X4LAN] NATIVE_GATE JOIN_AVDC_BAY tick=%llu id=%llx owner=%llx "
                               "state=%u flag=%u off=%u until=%016llx\r\n",
                               (unsigned long long)tick, (unsigned long long)b->id.key,
                               (unsigned long long)b->owner, now.state, (unsigned)now.flag, (unsigned)now.off,
                               (unsigned long long)now.until);
        if (n > 0 && n < (int)sizeof(row)) {
            crash_note_write(row, n);
        } else {
            ++lost;
        }
    }
    /* keep the motion traces' end marker at 512, then follow delayed dock events */
    if (initial || lost || tick - join_dq.base == 512 || tick - join_dq.base == JOIN_DQ_STEPS) {
        char row[192];
        const int n =
                snprintf(row, sizeof(row),
                         "[X4LAN] NATIVE_GATE JOIN_AVDC_QSTAT tick=%llu owners=%u bays=%u "
                         "truncated=%u lost=%u\r\n",
                         (unsigned long long)tick, join_dq.owners, join_dq.bays, join_dq.truncated, lost);
        if (n > 0 && n < (int)sizeof(row)) {
            crash_note_write(row, n);
        }
    }
}
/* The save sorts identities by runtime ID, the admission by portable key: read both fields from each local
 * record (a portable binary search would miss waiting containers at the save). Enumerate bays once; later
 * steps visit the retained IDs only. */
static void join_dq_start(uint64_t tick, const join_tables *mine) {
    if (!join_dq_on) {
        return;
    }
    memset(&join_dq, 0, sizeof(join_dq));
    join_dq.base = tick;
    for (uint32_t i = 0; i < mine->nids; i++) {
        const join_id_rec *r = &mine->ids[i];
        if (!r->portable) {
            continue;
        }
        unsigned char *o = join_object(r->runtime);
        uint64_t queues[6];
        if (!o || !join_stnw_kind(o)) {
            continue;
        }
        if (!join_read(o + 0x998, queues, sizeof(queues))) {
            ++join_dq.truncated;
            continue;
        }
        if (!(queues[1] || queues[3] || queues[5])) {
            continue;
        }
        if (join_dq.owners >= JOIN_DQ_CONTAINERS) {
            ++join_dq.truncated;
            continue;
        }
        join_dq.owner[join_dq.owners++].id = (join_dock_id){r->portable, r->runtime};
    }
    for (uint32_t i = 0; join_dq.owners && i < mine->nids; i++) {
        const join_id_rec *r = &mine->ids[i];
        uintptr_t vt = 0;
        unsigned char *o = r->portable ? join_object(r->runtime) : NULL;
        if (!o || !join_read(o, &vt, 8) || vt != (uintptr_t)X4P(JOIN_BAYS_VT)) {
            continue;
        }
        const uint64_t owner = join_dq_owner(o);
        if (!owner) {
            continue;
        }
        if (join_dq.bays >= JOIN_DQ_BAYS) {
            ++join_dq.truncated;
            continue;
        }
        join_dq_slot *b = &join_dq.bay[join_dq.bays++];
        b->id = (join_dock_id){r->portable, r->runtime};
        b->owner = owner;
    }
    join_dq_rows(tick, 1);
}
static void join_dq_step(uint64_t tick) {
    if (!join_dq_on || !join_dq.base || tick <= join_dq.base || tick - join_dq.base > JOIN_DQ_STEPS) {
        return;
    }
    join_dq_rows(tick, 0);
}
