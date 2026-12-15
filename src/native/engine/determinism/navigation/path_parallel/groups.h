/* Parallel pathing, part: the groups run; UpdateBatch's bookkeeping replayed. */

/* ---- Running the groups (any worker) ---- */

static void ppar_run_group(const ppar_group *G, unsigned char *tls) {
    uint64_t saved_time, saved_previous, saved_rng, zero = 0;
    uint32_t saved_view, zero_view = 0;
    memcpy(&saved_time, tls + X4_OFF_THREAD_STATE_GAME_TIME, 8);
    memcpy(&saved_previous, tls + X4_OFF_THREAD_STATE_PREVIOUS_TIME, 8);
    memcpy(&saved_rng, tls + X4_OFF_THREAD_STATE_RNG_STATE, 8);
    memcpy(&saved_view, tls + X4_OFF_THREAD_STATE_VIEW_SELECTOR, 4);
    ppar_agent_fn update = ppar_agent_override ? ppar_agent_override
                           : agent_installed   ? agent_update
                                               : (ppar_agent_fn)(void *)(X4P(PPAR_AGENT_UPDATE));
    LONG64 hinted = 0;
    __try {
        /* The inline mode's JobThread context: no synced game time, the published view. */
        memcpy(tls + X4_OFF_THREAD_STATE_GAME_TIME, &zero, 8);
        memcpy(tls + X4_OFF_THREAD_STATE_PREVIOUS_TIME, &zero, 8);
        memcpy(tls + X4_OFF_THREAD_STATE_VIEW_SELECTOR, &zero_view, 4);
        for (uint32_t i = ppar_now && G->count > 1u ? ppar_by_key(G->first) : G->first; i != UINT32_MAX;
             i = ppar_tasks[i].next) {
            ppar_task *k = &ppar_tasks[i];
            ppar_job *j = &ppar_jobs[k->batch];
            /* Keyed: the agent keys the word itself. Unkeyed: its batch's word, held by this group only. */
            const int carries = !k->mapped || !actor_all_on();
            uint64_t word =
                    carries ? j->chain : lockstep_seed(TRAVEL_DOMAIN, stats.issued, j->ordinal, 0, 0, 0);
            memcpy(tls + X4_OFF_THREAD_STATE_RNG_STATE, &word, 8);
            if (lean_mode && k->mapped && ppar_klass[i] != UINT32_MAX) {
                actor_all_hint_agent = k->agent;
                actor_all_hint_id = ppar_ids[i];
                actor_all_hint_klass = ppar_klass[i];
                ++hinted;
            }
            pdock_enter(i, k->agent);
            update(k->agent, &k->list, ppar_dt, ppar_time, k->cheap);
            pdock_leave(i, k->agent);
            actor_all_hint_agent = NULL;
            if (carries) {
                memcpy(&j->chain, tls + X4_OFF_THREAD_STATE_RNG_STATE, 8);
            }
        }
    } __finally {
        actor_all_hint_agent = NULL;
        memcpy(tls + X4_OFF_THREAD_STATE_GAME_TIME, &saved_time, 8);
        memcpy(tls + X4_OFF_THREAD_STATE_PREVIOUS_TIME, &saved_previous, 8);
        memcpy(tls + X4_OFF_THREAD_STATE_VIEW_SELECTOR, &saved_view, 4);
        memcpy(tls + X4_OFF_THREAD_STATE_RNG_STATE, &saved_rng, 8);
    }
    if (hinted) {
        InterlockedExchangeAdd64(&ppar_hints, hinted); /* once per group: no shared counter per agent */
    }
}
/* Take groups of t's pass until none is left; the groups this thread ran. */
static unsigned ppar_work(ppar_token *t) {
    unsigned char *tls = ppar_tls_here();
    unsigned ran = 0;
    if (!tls) {
        ppar_fail("tls");
        return 0;
    }
    LARGE_INTEGER a, b;
    QueryPerformanceCounter(&a);
    for (;;) {
        LONG i = InterlockedIncrement(&t->next) - 1;
        if (i >= InterlockedCompareExchange(&t->total, 0, 0)) {
            break;
        }
        ppar_run_group(&ppar_groups[ppar_schedule[i]], tls);
        ++ran;
        InterlockedIncrement(&t->done);
    }
    QueryPerformanceCounter(&b);
    if (ran) {
        InterlockedExchangeAdd64(&ppar_job_us_acc, (LONG64)ppar_us(a, b));
    }
    return ran;
}
/* A helper job (X4's thunk calls fn(arg) on a JobThread). */
static void ppar_helper(void *arg) {
    ppar_token *t = arg;
    InterlockedIncrement64(&ppar_helper_starts);
    if (InterlockedCompareExchange(&t->phase, 0, 0) == PPAR_PHASE_KEYS) {
        ppar_keys_work(t);
    }
    for (unsigned spins = 0; InterlockedCompareExchange(&t->phase, 0, 0) == PPAR_PHASE_KEYS; spins++) {
        if (spins < 256) {
            YieldProcessor();
        } else {
            SwitchToThread();
        }
    }
    unsigned ran = ppar_work(t);
    if (InterlockedCompareExchange(&t->own, 0, 0)) {
        for (unsigned spins = 0; InterlockedCompareExchange(&t->phase, 0, 0) != PPAR_PHASE_TAIL; spins++) {
            if (spins < 256) {
                YieldProcessor();
            } else {
                SwitchToThread();
            }
        }
        ppar_tail_work(t);
    }
    if (ran) {
        InterlockedExchangeAdd64(&ppar_helper_groups, ran);
    } else {
        InterlockedIncrement64(&ppar_helper_late);
    }
    InterlockedDecrement(&t->refs);
}
static ppar_token *ppar_token_take(void) {
    for (unsigned i = 0; i < PPAR_TOKENS; i++) {
        if (!InterlockedCompareExchange(&ppar_tokens[i].refs, 1, 0)) {
            return &ppar_tokens[i];
        }
    }
    ++ppar_no_token;
    ppar_tokens[PPAR_TOKENS].refs = 1;
    return &ppar_tokens[PPAR_TOKENS];
}

/* ---- UpdateBatch's bookkeeping, replayed ---- */

/* Every task's list into the command queue, in the inline order, under X4's lock (the batch job's splice). */
static void ppar_splice_all(void) {
    CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(X4P(PPAR_CMDQ_LOCK));
    ppar_list *queue = (ppar_list *)(X4P(PPAR_CMDQ));
    EnterCriticalSection(lock);
    InterlockedExchange((volatile LONG *)(X4P(PPAR_CMDQ_DIRTY)), 1);
    uint32_t n = 0;
    for (uint32_t i = 0; i < ppar_ntasks; i++) {
        if (ppar_tasks[i].list.size) {
            ppar_ranks[n].id = ppar_ids[i];
            ppar_ranks[n++].task = i;
        }
    }
    if (ppar_now) {
        qsort(ppar_ranks, n, sizeof(*ppar_ranks), ppar_rank_cmp);
    }
    ppar_spliced = n;
    for (uint32_t i = 0; i < n; i++) {
        ppar_list *list = &ppar_tasks[ppar_ranks[i].task].list;
        ppar_node *mine = list->head, *first = mine->next, *last = mine->prev, *end = queue->head,
                  *tail = end->prev;
        tail->next = first;
        first->prev = tail;
        last->next = end;
        end->prev = last;
        mine->next = mine->prev = mine;
        queue->size += list->size;
        list->size = 0;
    }
    LeaveCriticalSection(lock);
}
/* Every batch's members walked again as UpdateBatch walked them: 1 when no batch changed during the pass. */
static int ppar_walk_check(void) {
    int ok = 1;
    __try {
        for (unsigned b = 0; b < ppar_pass_batches && ok; b++) {
            const ppar_job *j = &ppar_jobs[b];
            unsigned char *batch = j->batch,
                          *sentinel = *(unsigned char **)(batch + X4_OFF_PATHING_BATCH_SENTINEL),
                          *node = j->start;
            if (*(uint64_t *)(batch + 8) != j->members) {
                ok = 0;
                break;
            }
            for (uint32_t i = 0; i < j->count; i++) {
                if (node == sentinel) {
                    node = *(unsigned char **)(sentinel + 8);
                }
                const ppar_task *k = &ppar_tasks[j->first + i];
                if (i + 16 < j->count) {
                    __builtin_prefetch(
                            k[16].node); /* where the walk is due in 16 steps (6 Dec: the chain's misses, up to 1 ms of 19,800 agents) */
                }
                if (node != k->node ||
                    *(unsigned char **)(node + X4_OFF_PATHING_LIST_NODE_AGENT) != k->agent) {
                    ok = 0;
                    break;
                }
                node = *(unsigned char **)(node + 8);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = 0;
    }
    return ok;
}
/* UpdateBatch's view cache reader registration (0xeaecec..0xeaed35) and release (0xeaeea5..0xeaeebe). */
static void ppar_readers_enter(void) {
    volatile LONG *readers = (volatile LONG *)(X4P(PPAR_READERS));
    for (LONG n = *readers; n; n = *readers) {
        if (InterlockedCompareExchange(readers, n + 1, n) == n) {
            return;
        }
    }
    EnterCriticalSection((CRITICAL_SECTION *)(X4P(PPAR_READERS_LOCK)));
    InterlockedIncrement(readers);
    LeaveCriticalSection((CRITICAL_SECTION *)(X4P(PPAR_READERS_LOCK)));
}
static void ppar_readers_leave(void) {
    if (InterlockedExchangeAdd((volatile LONG *)(X4P(PPAR_READERS)), -1) == 1) {
        SetEvent(*(HANDLE *)(X4P(PPAR_READERS_EVENT)));
    }
}
/* UpdateBatch's tail once per recorded batch (0xeaee60..0xeaee9e): the barrier count down, released at 0. */
static void ppar_barrier(unsigned char *manager, unsigned batches) {
    CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(manager + PPAR_M_LOCK);
    EnterCriticalSection(lock);
    for (unsigned b = 0; b < batches; b++) {
        LONG *jobs = (LONG *)(manager + PPAR_M_JOBS);
        if (*jobs && !--*jobs) {
            ReleaseSemaphore(*(HANDLE *)(manager + PPAR_M_BARRIER), 1, NULL);
        }
    }
    LeaveCriticalSection(lock);
}
/* A pass the walk could not lay out: run as the inline mode runs it, on this thread, batch after batch with
 * X4's own UpdateBatch (its tail counts the barrier down), each list spliced after its batch. The same
 * simulation; counted (inline=), no stop. */
static void ppar_run_inline(unsigned char *manager, unsigned n) {
    unsigned char *tls = ppar_tls_here();
    if (!tls || !ppar_task_heads) {
        ppar_fail("inline");
        ppar_barrier(manager, n);
        return;
    }
    ++ppar_inline_passes;
    if (ppar_keyed) {
        ppar_fail("keyed_inline");
    }
    ppar_update_fn update = ppar_update_override
                                    ? ppar_update_override
                                    : (ppar_update_fn)(void *)(X4P(X4_RVA_PATHING_MANAGER_UPDATE_BATCH));
    for (unsigned b = 0; b < n; b++) {
        ppar_job *j = &ppar_jobs[b];
        ppar_node *s = &ppar_task_heads[b];
        s->next = s->prev = s;
        ppar_list list = {s, 0};
        uint64_t saved_time, saved_previous, saved_rng,
                zero = 0, key = lockstep_seed(TRAVEL_DOMAIN, stats.issued, j->ordinal, 0, 0, 0);
        uint32_t saved_view, zero_view = 0;
        memcpy(&saved_time, tls + X4_OFF_THREAD_STATE_GAME_TIME, 8);
        memcpy(&saved_previous, tls + X4_OFF_THREAD_STATE_PREVIOUS_TIME, 8);
        memcpy(&saved_rng, tls + X4_OFF_THREAD_STATE_RNG_STATE, 8);
        memcpy(&saved_view, tls + X4_OFF_THREAD_STATE_VIEW_SELECTOR, 4);
        __try {
            memcpy(tls + X4_OFF_THREAD_STATE_GAME_TIME, &zero, 8);
            memcpy(tls + X4_OFF_THREAD_STATE_PREVIOUS_TIME, &zero, 8);
            memcpy(tls + X4_OFF_THREAD_STATE_VIEW_SELECTOR, &zero_view, 4);
            memcpy(tls + X4_OFF_THREAD_STATE_RNG_STATE, &key, 8);
            update(manager, &list, j->batch + 8, j->batch[0]);
        } __finally {
            memcpy(tls + X4_OFF_THREAD_STATE_GAME_TIME, &saved_time, 8);
            memcpy(tls + X4_OFF_THREAD_STATE_PREVIOUS_TIME, &saved_previous, 8);
            memcpy(tls + X4_OFF_THREAD_STATE_VIEW_SELECTOR, &saved_view, 4);
            memcpy(tls + X4_OFF_THREAD_STATE_RNG_STATE, &saved_rng, 8);
        }
        CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(X4P(PPAR_CMDQ_LOCK));
        ppar_list *queue = (ppar_list *)(X4P(PPAR_CMDQ));
        EnterCriticalSection(lock);
        InterlockedExchange((volatile LONG *)(X4P(PPAR_CMDQ_DIRTY)), 1);
        if (list.size) {
            ppar_node *mine = list.head, *first = mine->next, *last = mine->prev, *end = queue->head,
                      *tail = end->prev;
            tail->next = first;
            first->prev = tail;
            last->next = end;
            end->prev = last;
            mine->next = mine->prev = mine;
            queue->size += list.size;
        }
        LeaveCriticalSection(lock);
    }
    ppar_last_tick = stats.issued;
    ++ppar_passes;
    ppar_batches += n;
}
