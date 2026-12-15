/* Parallel pathing, part: the pass. */

/* ---- The pass ---- */

/* The recorded pass, on the pathing thread in RunPass's barrier wait, the manager's lock left. */
static int ppar_pass(unsigned char *manager);
static void ppar_run_pass(void) {
    unsigned n = ppar_count;
    ppar_pass_open = 0;
    ppar_count = 0;
    ppar_pass_batches = n;
    if (!n) {
        return;
    }
    ppar_pass(*(unsigned char **)(X4P(PPAR_MANAGER)));
}
/* The pass over ppar_pass_batches batches. path_pass.h's own pass (ppass_manager): 0 when it did not run
 * (nothing updated, the write lock still held), else 1 with the write lock held again. */
static int ppar_pass(unsigned char *manager) {
    const unsigned n = ppar_pass_batches;
    const int own_pass = ppass_manager != NULL;
    LARGE_INTEGER t0, t1, t2, t3, t4;
    QueryPerformanceCounter(&t0);
    memcpy(&ppar_dt, manager + PPAR_M_DT, 4);
    memcpy(&ppar_time, manager + PPAR_M_TIME, 8);
    if (!ppar_tables() || !ppar_walk_lists()) {
        if (own_pass) {
            return 0;
        }
        ppar_run_inline(manager, n);
        return 1;
    }
    /* The helpers are queued before the key stage, so they share it; the groups follow once built. */
    ppar_token *t = ppar_token_take();
    InterlockedExchange(&t->next, 0);
    InterlockedExchange(&t->done, 0);
    InterlockedExchange(&t->total, 0);
    InterlockedExchange(&t->key_next, 0);
    InterlockedExchange(&t->key_done, 0);
    InterlockedExchange(&t->key_fault, 0);
    InterlockedExchange(&t->tail_next, 0);
    InterlockedExchange(&t->tail_done, 0);
    InterlockedExchange(&t->tail_chunks, 0);
    InterlockedExchange(&t->own, own_pass);
    const LONG chunks = (LONG)((ppar_ntasks + ppar_key_chunk - 1u) / ppar_key_chunk);
    InterlockedExchange(&t->key_chunks, chunks);
    InterlockedExchange64(&t->pass, (LONG64)ppar_passes + 1);
    InterlockedExchange64(&ppar_job_us_acc, 0);
    MemoryBarrier();
    InterlockedExchange(&t->phase, PPAR_PHASE_KEYS);
    LONG64 starts = InterlockedCompareExchange64(&ppar_helper_starts, 0, 0);
    unsigned want = ppar_ntasks > 1 ? ppar_ntasks - 1 : 0;
    unsigned helpers = t == &ppar_tokens[PPAR_TOKENS] ? 0 : (ppar_helpers < want ? ppar_helpers : want),
             queued = 0;
    for (unsigned h = 0; h < helpers; h++) {
        memset(ppar_payload, 0, sizeof(ppar_payload));
        *(void **)ppar_payload = t;
        *(void **)(ppar_payload + 8) = (void *)ppar_helper;
        InterlockedIncrement(&t->refs);
        int r = ppar_queue_override
                        ? ppar_queue_override(*(void **)(X4P(PPAR_JTM)), X4P(TRAVEL_JOB_THUNK), ppar_payload,
                                              1, 0)
                        : ((travel_queue_fn)(X4P(TRAVEL_QUEUE)))(*(void **)(X4P(PPAR_JTM)),
                                                                 X4P(TRAVEL_JOB_THUNK), ppar_payload, 1, 0);
        if (r < 0) {
            InterlockedDecrement(&t->refs);
            InterlockedIncrement64(&ppar_queue_refused);
            break;
        }
        ++queued;
    }
    if (!own_pass && ppar_lists_event) {
        SetEvent(ppar_lists_event);
    }
    LARGE_INTEGER k0, k1;
    QueryPerformanceCounter(&k0);
    ppar_keys_work(t);
    for (unsigned spins = 0; InterlockedCompareExchange(&t->key_done, 0, 0) < chunks; spins++) {
        if (spins < 256) {
            YieldProcessor();
        } else {
            SwitchToThread();
        }
    }
    QueryPerformanceCounter(&k1);
    ppar_last_keys_us = ppar_us(k0, k1);
    ppar_sum_keys_us += ppar_last_keys_us;
    const int fault = InterlockedCompareExchange(&t->key_fault, 0, 0) != 0;
    if ((own_pass && !ppass_keyed(fault)) || fault ||
        !ppar_walk_finish()) { /* the groups are always built: the last is never an own pass's */
        /* Release the helpers with nothing to do, then the pass as the inline mode runs it. */
        if (fault) {
            ppar_stage = "keys_fault";
        }
        MemoryBarrier();
        InterlockedExchange(&t->phase, own_pass ? PPAR_PHASE_TAIL : PPAR_PHASE_GROUPS);
        InterlockedDecrement(&t->refs);
        ppar_last_helpers = queued;
        if (own_pass) {
            return 0;
        }
        ppar_run_inline(manager, n);
        return 1;
    }
    if (own_pass && ppar_lists_event) {
        SetEvent(ppar_lists_event); /* no agent moves to another batch any more */
    }
    ppar_make_schedule(ppar_order);
    QueryPerformanceCounter(&t1);
    ppar_readers_enter();
    InterlockedExchange(&t->total, (LONG)ppar_ngroups);
    MemoryBarrier();
    InterlockedExchange(&t->phase, PPAR_PHASE_GROUPS);
    pdock_own_thread = 1;
    unsigned own = ppar_work(t);
    pdock_own_thread = 0;
    InterlockedExchangeAdd64(&ppar_own_groups, own);
    QueryPerformanceCounter(&t2);
    for (unsigned spins = 0; InterlockedCompareExchange(&t->done, 0, 0) < (LONG)ppar_ngroups; spins++) {
        if (spins < 256) {
            YieldProcessor();
        } else {
            SwitchToThread();
        }
    }
    QueryPerformanceCounter(&t3);
    ppar_last_joined = (uint64_t)(InterlockedCompareExchange64(&ppar_helper_starts, 0, 0) - starts);
    ppar_readers_leave();
    pdock_after_pass(ppar_ntasks);
    if (!ppar_walk_check()) {
        ppar_fail("batch_changed");
    }
    ppar_splice_all();
    ppar_deal_write();
    for (unsigned b = 0; b < n; b++) {
        if (ppar_jobs[b].cursor_after) {
            *(unsigned char **)(ppar_jobs[b].batch + 0x18) = ppar_jobs[b].cursor_after;
        }
    }
    if (!own_pass) {
        ppar_barrier(manager, n);
    } else {
        LARGE_INTEGER u0, u1;
        QueryPerformanceCounter(&u0);
        ppass_upgrade(manager + 0x40u); /* RunPass's write lock for its last walk; left by ppass_run */
        InterlockedExchange(&t->tail_chunks, chunks);
        MemoryBarrier();
        InterlockedExchange(&t->phase, PPAR_PHASE_TAIL);
        ppar_tail_work(t);
        for (unsigned spins = 0; InterlockedCompareExchange(&t->tail_done, 0, 0) < chunks; spins++) {
            if (spins < 256) {
                YieldProcessor();
            } else {
                SwitchToThread();
            }
        }
        QueryPerformanceCounter(&u1);
        ppass_tail_us = ppar_us(u0, u1);
        ppass_sum_tail_us += ppass_tail_us;
    }
    InterlockedDecrement(&t->refs);
    QueryPerformanceCounter(&t4);
    ppar_last_helpers = queued;
    ppar_last_walk_us = ppar_us(t0, t1);
    ppar_last_pass_us = ppar_us(t1, t3);
    ppar_last_wait_us = ppar_us(t2, t3);
    ppar_last_splice_us = ppar_us(t3, t4);
    ppar_last_job_us = (uint64_t)InterlockedCompareExchange64(&ppar_job_us_acc, 0, 0);
    ppar_sum_walk_us += ppar_last_walk_us;
    ppar_sum_pass_us += ppar_last_pass_us;
    ppar_sum_wait_us += ppar_last_wait_us;
    ppar_sum_splice_us += ppar_last_splice_us;
    ppar_sum_job_us += ppar_last_job_us;
    if (ppar_last_pass_us > ppar_max_pass_us) {
        ppar_max_pass_us = ppar_last_pass_us;
    }
    if (ppar_alts || ppar_now) {
        const uint64_t us = ppar_us(t0, t4);
        const unsigned a = ppar_alt_now(),
                       turn = ppar_now ? (unsigned)(stats.issued % ppar_now) : PPAR_KEYED_MAX;
        ++ppar_alt_passes[a];
        ppar_alt_us[a] += us;
        ppar_alt_full[a] += ppar_last_full;
        if (us > ppar_alt_max[a]) {
            ppar_alt_max[a] = us;
        }
        if (turn < PPAR_KEYED_MAX) {
            ppar_turn_us[turn] += us;
            ppar_turn_full[turn] = ppar_last_full;
        }
    }
    ++ppar_passes;
    ppar_batches += n;
    ppar_last_tick = stats.issued;
    if (!InterlockedCompareExchange64(&ppar_failures, 0, 0)) {
        ppar_stage = "done";
    }
    /* The travel module's join timing (core/gate.c path_release): dispatch, the tasks' span, job time. */
    travel_tick = stats.issued;
    travel_first_qpc = (uint64_t)t1.QuadPart;
    travel_last_qpc = (uint64_t)t4.QuadPart;
    travel_last_us = ppar_last_job_us;
    if (ppar_last_job_us > travel_max_us) {
        travel_max_us = ppar_last_job_us;
    }
    return 1;
}
static DWORD WINAPI ppar_wait(HANDLE handle, DWORD milliseconds) {
    if (ppar_pass_open) {
        ppar_run_pass();
    }
    return WaitForSingleObject(handle, milliseconds);
}
