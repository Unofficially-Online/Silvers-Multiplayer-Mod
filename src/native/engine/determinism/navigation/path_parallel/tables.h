/* Parallel pathing, part: tables, timing and the keyed turns. */

/* ---- Tables and timing ---- */

static int ppar_on(void) {
    return InterlockedCompareExchange(&ppar_active, 0, 0) != 0;
}
static uint64_t ppar_us(LARGE_INTEGER from, LARGE_INTEGER to) {
    static LARGE_INTEGER f;
    if (!f.QuadPart) {
        QueryPerformanceFrequency(&f);
    }
    return f.QuadPart && to.QuadPart >= from.QuadPart
                   ? (uint64_t)((to.QuadPart - from.QuadPart) * 1000000 / f.QuadPart)
                   : 0;
}
static void ppar_fail(const char *stage) {
    ppar_stage = stage;
    InterlockedIncrement64(&ppar_failures);
}
static unsigned char *ppar_tls_here(void) {
    if (ppar_tls_override) {
        return ppar_tls_override();
    }
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    return slots ? (unsigned char *)slots[0] : NULL;
}
static int ppar_tables(void) {
    if (ppar_tasks) {
        return 1;
    }
    ppar_tasks = VirtualAlloc(NULL, sizeof(*ppar_tasks) * PPAR_MAX_TASKS, MEM_COMMIT | MEM_RESERVE,
                              PAGE_READWRITE);
    ppar_task_heads = VirtualAlloc(NULL, sizeof(*ppar_task_heads) * PPAR_MAX_TASKS, MEM_COMMIT | MEM_RESERVE,
                                   PAGE_READWRITE);
    ppar_parent = VirtualAlloc(NULL, sizeof(uint32_t) * PPAR_MAX_TASKS * 3, MEM_COMMIT | MEM_RESERVE,
                               PAGE_READWRITE);
    ppar_groups = VirtualAlloc(NULL, sizeof(*ppar_groups) * PPAR_MAX_TASKS, MEM_COMMIT | MEM_RESERVE,
                               PAGE_READWRITE);
    ppar_map = VirtualAlloc(NULL, sizeof(*ppar_map) * PPAR_MAP, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    ppar_ids =
            VirtualAlloc(NULL, sizeof(*ppar_ids) * PPAR_MAX_TASKS, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    ppar_leaders = VirtualAlloc(NULL, sizeof(*ppar_leaders) * PPAR_MAX_TASKS, MEM_COMMIT | MEM_RESERVE,
                                PAGE_READWRITE);
    ppar_ranks = VirtualAlloc(NULL, sizeof(*ppar_ranks) * PPAR_MAX_TASKS, MEM_COMMIT | MEM_RESERVE,
                              PAGE_READWRITE);
    ppar_klass = VirtualAlloc(NULL, sizeof(*ppar_klass) * PPAR_MAX_TASKS, MEM_COMMIT | MEM_RESERVE,
                              PAGE_READWRITE);
    if (!ppar_tasks || !ppar_task_heads || !ppar_parent || !ppar_groups || !ppar_map || !ppar_ids ||
        !ppar_leaders || !ppar_klass || !ppar_ranks) {
        return 0;
    }
    ppar_root_group = ppar_parent + PPAR_MAX_TASKS;
    ppar_schedule = ppar_parent + 2 * PPAR_MAX_TASKS;
    return 1;
}

/* ---- Keyed turns ---- */

/* native_gate_path_keyed = P: X4 gives the first N agents of a batch from its cursor the full update, so
 * which ships moved depended on every ship before them; one ship made or lost on one PC moved every later
 * turn. With P an agent of a kind 1 batch (the far ships) with a portable key gets the full update in the
 * steps where step % P == mix(key) % P, the key its formation leader's when the leader is in the pass; any
 * other agent every step. No cursor moves; a group's tasks and the command lists go in key order. */
static int ppar_rank_cmp(const void *a, const void *b) {
    const ppar_rank *x = a, *y = b;
    const uint64_t p = x->id - 1u, q = y->id - 1u; /* no key (0): last, in task order */
    return p != q ? (p < q ? -1 : 1) : x->task < y->task ? -1 : x->task > y->task;
}
static unsigned ppar_alt_now(void) {
    return ppar_alts ? (unsigned)(stats.issued / ppar_alt_every % ppar_alts) : 0u;
}
static unsigned ppar_period(void) {
    return ppar_alts ? ppar_alt[ppar_alt_now()] : ppar_keyed;
}
/* 1: this step is not the agent's turn. */
static unsigned char ppar_keyed_cheap(uint64_t id, unsigned char flag) {
    return flag && id && lockstep_mix(id) % ppar_now != stats.issued % ppar_now;
}
/* A group's tasks in the order of their keys (no key: last, in task order): a merge sort of the links, on the
 * group's own thread. Returns the new first. */
static uint32_t ppar_by_key(uint32_t head) {
    for (uint32_t run = 1;; run *= 2u) {
        uint32_t p = head, out = UINT32_MAX, tail = UINT32_MAX, merges = 0;
        while (p != UINT32_MAX) {
            uint32_t q = p, np = 0, nq = run;
            ++merges;
            while (np < run && q != UINT32_MAX) {
                ++np;
                q = ppar_tasks[q].next;
            }
            while (np || (nq && q != UINT32_MAX)) {
                uint32_t e;
                if (!np || (nq && q != UINT32_MAX && ppar_ids[q] - 1u < ppar_ids[p] - 1u)) {
                    e = q;
                    q = ppar_tasks[q].next;
                    --nq;
                } else {
                    e = p;
                    p = ppar_tasks[p].next;
                    --np;
                }
                if (tail == UINT32_MAX) {
                    out = e;
                } else {
                    ppar_tasks[tail].next = e;
                }
                tail = e;
            }
            p = q;
        }
        if (tail != UINT32_MAX) {
            ppar_tasks[tail].next = UINT32_MAX;
        }
        if (merges <= 1u) {
            return out;
        }
        head = out;
    }
}
