/* Parallel pathing, part: the walk: every batch's agents in UpdateBatch's order. */

/* ---- The walk: every batch's agents in UpdateBatch's order, the count rule, the cursor it leaves ---- */

static uint32_t ppar_find(uint32_t x) {
    while (ppar_parent[x] != x) {
        ppar_parent[x] = ppar_parent[ppar_parent[x]];
        x = ppar_parent[x];
    }
    return x;
}
static void ppar_union(uint32_t a, uint32_t b) {
    a = ppar_find(a);
    b = ppar_find(b);
    if (a == b) {
        return;
    }
    if (a < b) {
        ppar_parent[b] = a;
    } else {
        ppar_parent[a] = b; /* the smaller index is the root: deterministic */
    }
}
static unsigned ppar_slot_of(const unsigned char *agent) {
    uint64_t h = lockstep_mix((uint64_t)(uintptr_t)agent);
    return (unsigned)h & ppar_map_mask;
}
static void ppar_map_put(unsigned char *agent, uint32_t task) {
    for (unsigned s = ppar_slot_of(agent), n = 0; n <= ppar_map_mask; n++, s = (s + 1) & ppar_map_mask) {
        ppar_slot *e = &ppar_map[s];
        if (e->epoch != ppar_map_epoch) {
            e->agent = agent;
            e->task = task;
            e->epoch = ppar_map_epoch;
            return;
        }
        if (e->agent == agent) {
            return; /* an agent in two batches keeps its first task (the walk check refuses such a pass) */
        }
    }
}
static int ppar_map_get(const unsigned char *agent, uint32_t *task) {
    for (unsigned s = ppar_slot_of(agent), n = 0; n <= ppar_map_mask; n++, s = (s + 1) & ppar_map_mask) {
        const ppar_slot *e = &ppar_map[s];
        if (e->epoch != ppar_map_epoch) {
            return 0;
        }
        if (e->agent == agent) {
            *task = e->task;
            return 1;
        }
    }
    return 0;
}
#include "determinism/navigation/path_parallel/c_kept_dock.h"
#include "determinism/navigation/path_parallel/dock_group.h"

/* UpdateBatch's visit order: from the cursor (+0x18), the sentinel (+0x10) skipped, for the member count
 * (+8); a node's next at +8, its agent at +0x10. N full updates, then cheap (a kind 1 batch: never before
 * index 0x65); the cursor goes to the agent after the one where the rule turned. The lists are walked one
 * node of every batch per round, so the batches' cache misses overlap. */
/* 1. The lists (the pathing thread, before any helper is queued). */
static int ppar_walk_lists(void) {
    uint32_t t = 0;
    const uint64_t n_full = pbud_n ? pbud_n : 100u;
    static unsigned char *node_of[PPAR_MAX_BATCHES], *sentinel_of[PPAR_MAX_BATCHES],
            cheap_of[PPAR_MAX_BATCHES];
    LARGE_INTEGER q0, q1;
    QueryPerformanceCounter(&q0);
    int ok = 1;
    __try {
        for (unsigned b = 0; b < ppar_pass_batches; b++) {
            ppar_job *j = &ppar_jobs[b];
            unsigned char *batch = j->batch;
            uint64_t members = *(uint64_t *)(batch + 8);
            unsigned char *sentinel = *(unsigned char **)(batch + X4_OFF_PATHING_BATCH_SENTINEL),
                          *node = *(unsigned char **)(batch + X4_OFF_PATHING_BATCH_RESUME_NODE);
            if (!sentinel || members > PPAR_MAX_TASKS || t + members > PPAR_MAX_TASKS) {
                ok = 0;
                ppar_stage = "walk_size";
                break;
            }
            if (node == sentinel) {
                node = *(unsigned char **)(sentinel + 8);
            }
            j->start = node;
            j->first = t;
            j->count = (uint32_t)members;
            j->cursor_after = NULL;
            j->unmapped_first = UINT32_MAX;
            j->members = members;
            j->chain = lockstep_seed(TRAVEL_DOMAIN, stats.issued, j->ordinal, 0, 0, 0);
            node_of[b] = node;
            sentinel_of[b] = sentinel;
            cheap_of[b] = 0;
            t += (uint32_t)members;
        }
        ppar_now = ppar_period();
        for (uint32_t i = 0, left = ok ? ppar_pass_batches : 0; left && ok; i++) {
            left = 0;
            for (unsigned b = 0; b < ppar_pass_batches; b++) {
                ppar_job *j = &ppar_jobs[b];
                if (i >= j->count) {
                    continue;
                }
                ++left;
                unsigned char *sentinel = sentinel_of[b], *node = node_of[b];
                if (node == sentinel) {
                    node = *(unsigned char **)(sentinel + 8);
                }
                unsigned char *agent =
                        node ? *(unsigned char **)(node + X4_OFF_PATHING_LIST_NODE_AGENT) : NULL;
                if (!node || node == sentinel || !agent) {
                    ok = 0;
                    ppar_stage = "walk";
                    break;
                }
                ppar_task *k = &ppar_tasks[j->first + i];
                k->agent = agent;
                k->node = node;
                k->batch = (uint16_t)b;
                k->cheap = cheap_of[b];
                k->next = UINT32_MAX;
                unsigned char *next = *(unsigned char **)(node + 8);
                if (next == sentinel) {
                    next = *(unsigned char **)(sentinel + 8);
                }
                if (!ppar_now && !cheap_of[b] && (j->batch[0] == 0 || i > PPAR_KIND1_KEPT) &&
                    i >= n_full - 1u) {
                    cheap_of[b] = 1;
                    j->cursor_after = next;
                }
                node_of[b] = next;
                __builtin_prefetch(next);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = 0;
        ppar_stage = "walk_fault";
    }
    if (!ok) {
        return 0;
    }
    ppar_ntasks = t;
    QueryPerformanceCounter(&q1);
    ppar_last_lists_us = ppar_us(q0, q1);
    ppar_sum_lists_us += ppar_last_lists_us;
    return 1;
}
/* 2. Keys and formation leaders of tasks lo..hi-1, any thread of the pass (each task's own fields only),
 * through a pipeline of prefetches PPAR_LOOK tasks apart: the agent's lines, then its object's runtime ID and
 * formation vector, then the leader and the identity cache entry. 0: a fault. */
static int ppar_keys_range(uint32_t lo, uint32_t hi) {
    unsigned char *ring_object[4 * PPAR_LOOK], *ring_formation[4 * PPAR_LOOK], **ring_begin[4 * PPAR_LOOK];
    uint64_t ring_runtime[4 * PPAR_LOOK];
    int ok = 1;
    __try {
        for (uint32_t s = lo; s < hi + 3u * PPAR_LOOK; s++) {
            if (s < hi) {
                const unsigned char *a = ppar_tasks[s].agent;
                __builtin_prefetch(a + PPAR_OBJECT);
                __builtin_prefetch(a + PPAR_FORMATION);
            }
            if (s >= lo + PPAR_LOOK && s - PPAR_LOOK < hi) {
                const uint32_t i = s - PPAR_LOOK, r = i & (4 * PPAR_LOOK - 1u);
                const unsigned char *a = ppar_tasks[i].agent;
                unsigned char *object = NULL, *f = *(unsigned char **)(a + PPAR_FORMATION);
                if (!actor_all_read(a + PPAR_OBJECT, &object, 8)) {
                    object = NULL;
                }
                ring_object[r] = object;
                ring_formation[r] = f;
                if (object) {
                    __builtin_prefetch(object + 8);
                }
                if (f) {
                    __builtin_prefetch(f + PPAR_F_MEMBERS);
                }
            }
            if (s >= lo + 2u * PPAR_LOOK && s - 2u * PPAR_LOOK < hi) {
                const uint32_t i = s - 2u * PPAR_LOOK, r = i & (4 * PPAR_LOOK - 1u);
                uint64_t runtime = 0;
                if (ring_object[r] && !actor_all_read(ring_object[r] + 8, &runtime, 8)) {
                    runtime = 0;
                }
                ring_runtime[r] = runtime;
                if (runtime && !ppar_identity_override) {
                    world_identity_prefetch(runtime);
                }
                unsigned char **begin = NULL;
                if (ring_formation[r]) {
                    unsigned char **b0 = *(unsigned char ***)(ring_formation[r] + PPAR_F_MEMBERS),
                                  **b1 = *(unsigned char ***)(ring_formation[r] + PPAR_F_MEMBERS + 8);
                    if (b0 && b1 > b0) {
                        begin = b0;
                        __builtin_prefetch(b0);
                    }
                }
                ring_begin[r] = begin;
            }
            if (s >= lo + 3u * PPAR_LOOK) {
                const uint32_t i = s - 3u * PPAR_LOOK, r = i & (4 * PPAR_LOOK - 1u);
                ppar_task *k = &ppar_tasks[i];
                unsigned klass = 0;
                uint64_t id = ppar_identity_override ? ppar_identity_override(k->agent)
                              : ring_runtime[r]      ? world_identity_key(ring_runtime[r], &klass)
                                                     : 0;
                k->mapped = id != 0;
                ppar_ids[i] = id;
                ppar_klass[i] = ppar_identity_override
                                        ? UINT32_MAX
                                        : klass; /* path_lean: no hand-over of a test's stand-in ID */
                ppar_leaders[i] = ring_begin[r] ? ring_begin[r][0] : NULL;
                ppar_node *h = &ppar_task_heads[i];
                h->next = h->prev = h;
                k->list.head = h;
                k->list.size = 0;
                pdock_key(i, k->agent);
                if (ppass_manager) {
                    ppass_agent(k);
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = 0;
    }
    return ok;
}
/* Claim pieces of the key stage of t's pass until none is left (the pathing thread, every helper in time). */
static void ppar_keys_work(ppar_token *t) {
    uint64_t saved = 0;
    const int own = InterlockedCompareExchange(&t->own, 0, 0) != 0;
    if (own && !ppass_stage_enter(&saved)) {
        return; /* no TLS block: the other threads take the pieces */
    }
    for (;;) {
        LONG c = InterlockedIncrement(&t->key_next) - 1;
        if (c >= InterlockedCompareExchange(&t->key_chunks, 0, 0)) {
            break;
        }
        const uint32_t lo = (uint32_t)c * ppar_key_chunk,
                       hi = lo + ppar_key_chunk < ppar_ntasks ? lo + ppar_key_chunk : ppar_ntasks;
        if (!ppar_keys_range(lo, hi)) {
            InterlockedExchange(&t->key_fault, 1);
        }
        InterlockedIncrement(&t->key_done);
    }
    if (own) {
        ppass_stage_leave(saved);
    }
}
/* path_pass.h's last stage: every agent's count once every update is over, claimed like the key stage. */
static void ppar_tail_work(ppar_token *t) {
    for (;;) {
        LONG c = InterlockedIncrement(&t->tail_next) - 1;
        if (c >= InterlockedCompareExchange(&t->tail_chunks, 0, 0)) {
            break;
        }
        const uint32_t lo = (uint32_t)c * ppar_key_chunk,
                       hi = lo + ppar_key_chunk < ppar_ntasks ? lo + ppar_key_chunk : ppar_ntasks;
        if (!ppass_tail_range(lo, hi)) {
            ppar_fail("pass_tail");
        }
        InterlockedIncrement(&t->tail_done);
    }
}
/* 3. On the pathing thread once every piece is done: the map in task order (an agent in two batches keeps
 * its first task; the walk check refuses such a pass), the unkeyed agents of each batch joined, the batches'
 * order hashes, every formation member with its leader when the leader is in the pass, the groups. */
static int ppar_walk_finish(void) {
    LARGE_INTEGER q0, q1;
    QueryPerformanceCounter(&q0);
    const uint32_t t = ppar_ntasks;
    uint64_t hash = 0xcbf29ce484222325ULL, unmapped = 0;
    uint32_t size = 1024u;
    while (size < 2u * t && size < PPAR_MAP) {
        size <<= 1;
    }
    ppar_map_mask = size - 1u;
    if (++ppar_map_epoch == 0) {
        memset(ppar_map, 0, sizeof(*ppar_map) * PPAR_MAP);
        ppar_map_epoch = 1;
    }
    const int all = actor_all_on();
    for (uint32_t i = 0; i < t; i++) {
        if (i + 8 < t) {
            __builtin_prefetch(&ppar_map[ppar_slot_of(ppar_tasks[i + 8].agent)]);
        }
        ppar_task *k = &ppar_tasks[i];
        ppar_parent[i] = i;
        ppar_map_put(k->agent, i);
        if (!k->mapped || !all) {
            ppar_job *j = &ppar_jobs[k->batch];
            ++unmapped;
            if (j->unmapped_first == UINT32_MAX) {
                j->unmapped_first = i;
            } else {
                ppar_union(j->unmapped_first, i);
            }
        }
    }
    for (unsigned b = 0; b < ppar_pass_batches; b++) {
        ppar_job *j = &ppar_jobs[b];
        uint64_t bh = 0xcbf29ce484222325ULL;
        for (uint32_t i = 0; i < j->count; i++) {
            bh = path_det_fnv(bh, &ppar_ids[j->first + i], 8);
        }
        j->hash = bh;
        hash = path_det_fnv(hash, &j->ordinal, 4);
        hash = path_det_fnv(hash, &bh, 8);
    }
    ppar_last_hash = hash;
    ppar_last_unmapped = unmapped;
    uint64_t members = 0;
    uint32_t full = 0;
    for (uint32_t i = 0; i < t; i++) {
        uint32_t leader;
        const int led = ppar_leaders[i] && ppar_map_get(ppar_leaders[i], &leader);
        if (led) {
            ppar_union(i, leader);
            ++members;
        }
        if (ppar_now) {
            ppar_tasks[i].cheap = ppar_keyed_cheap(led && ppar_ids[leader] ? ppar_ids[leader] : ppar_ids[i],
                                                   ppar_jobs[ppar_tasks[i].batch].batch[0]);
        }
        full += !ppar_tasks[i].cheap;
    }
    ppar_last_members = members;
    ppar_last_full = full;
    pdock_merge(t);
    /* Groups: each root's tasks in the inline order (task index order), linked first..last. */
    uint32_t g = 0;
    for (uint32_t i = 0; i < t; i++) {
        uint32_t r = ppar_find(i);
        if (r == i) {
            ppar_root_group[i] = g;
            ppar_groups[g].first = ppar_groups[g].last = i;
            ppar_groups[g].count = 1;
            ++g;
            continue;
        }
        ppar_group *G = &ppar_groups[ppar_root_group[r]];
        ppar_tasks[G->last].next = i;
        G->last = i;
        ++G->count;
    }
    ppar_ngroups = g;
    uint32_t largest = 0;
    for (uint32_t i = 0; i < g; i++) {
        if (ppar_groups[i].count > largest) {
            largest = ppar_groups[i].count;
        }
    }
    ppar_last_groups = g;
    ppar_last_largest = largest;
    QueryPerformanceCounter(&q1);
    ppar_last_groups_us = ppar_us(q0, q1);
    ppar_sum_groups_us += ppar_last_groups_us;
    return 1;
}
/* The schedule: indices into ppar_groups. Largest first balances the workers (a counting sort by size, then
 * index); forward and reverse (by first task) are the order tests. The order does not change the result. */
static void ppar_make_schedule(int order) {
    if (order != PPAR_ORDER_SIZE) {
        for (uint32_t i = 0; i < ppar_ngroups; i++) {
            ppar_schedule[i] = order == PPAR_ORDER_REVERSE ? ppar_ngroups - 1 - i : i;
        }
        return;
    }
    uint32_t *start = ppar_root_group;
    const uint32_t largest = ppar_last_largest; /* the root map is free once the groups are built */
    memset(start, 0, sizeof(uint32_t) * (largest + 1u));
    for (uint32_t i = 0; i < ppar_ngroups; i++) {
        ++start[largest - ppar_groups[i].count];
    }
    for (uint32_t d = 0, at = 0; d <= largest; d++) {
        uint32_t c = start[d];
        start[d] = at;
        at += c;
    }
    for (uint32_t i = 0; i < ppar_ngroups; i++) {
        ppar_schedule[start[largest - ppar_groups[i].count]++] = i;
    }
}
