/* Travel determinism: the pathing pass's batch jobs run in batch order, not on X4's job threads at random.
 * A wingman reads its formation leader's travel flags, which the leader's own update writes in the same pass,
 * often on another job thread, so a ship started travel one pass apart on two PCs. RunPass's two job queue
 * calls go through here: each batch runs inline on the pathing thread with a fixed job context and key, or
 * is only recorded for path_parallel when that is on. Also here: the pathing join's timing (PATH_JOIN rows).
 * On in every session: native_gate_travel_determinism; needs native_gate_serial_pathing, _path_determinism.
 * History: docs/native/history/travel_determinism.md */

/* Entry points (callers in core/gate.c unless named).
 *   travel_arm()                           gate.travel_determinism: UI thread, before the first frame
 *   travel_queue(mgr, cb, payload, ...)    called by X4 from RunPass's two queue calls, on the pathing thread
 *   travel_restore()                       at the stop
 *   travel_owned()                         the gate's checks of every patched site
 *   travel_overlaps, travel_unpatch_copy   fp_patch_view: other modules' pins see X4's bytes
 *   travel_join_timing, travel_pre_timing, travel_post_timing   path_release, every step (MoveWorker)
 *   travel_join_row(min_us, out, cap)      the PATH_JOIN row
 *   travel_status(out, capacity)           gate.travel_determinism_status
 * The gate.* methods are in determinism/navigation/lua/travel_determinism_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_travel_determinism   on; needs native_gate_serial_pathing and the path budget bit of
 *                                    native_gate_path_determinism
 * Status: the pass (batches, agents, the order hash), forwarded jobs, failures, then the join's timing. */

/* ---- The two queue calls ---- */

#define TRAVEL_SITE_A 0xeae940u /* aligned word holding the rel32 at 0xeae943 */
#define TRAVEL_SITE_B 0xeae9a0u /* aligned word holding the rel32 at 0xeae9a1 */
#define TRAVEL_QUEUE 0x14bc2d0u
#define TRAVEL_JOB_THUNK 0xf29cd0u
#define TRAVEL_BATCH_JOB 0xeaeb60u
#define TRAVEL_SLOT 4048u
#define TRAVEL_DOMAIN 0x58344c5452415645ULL /* "X4LTRAVE" */
typedef int (*travel_queue_fn)(void *, void *, void *, unsigned, unsigned);
typedef void (*travel_job_fn)(void *, void *);
static int travel_pins(void) {
    return hash_ok(X4P(0xeae3c0), 1939,
                   "bf0257fcb5e544638c7b2ce0d85e1a6b3c5abeaf1aa6839ebbf2ee50ccddb13b") && /* RunPass */
           hash_ok(X4P(TRAVEL_BATCH_JOB), 339,
                   "160804451a484e2717cf4d09c259a570fbc7439af163764d020e530b08f9156e") &&
           hash_ok(X4P(TRAVEL_JOB_THUNK), 132,
                   "a16058aac9e81a35586aeadc02cd42ab45f9a194059099ba0af6a548f9b79022") &&
           /* Barrier semaphore created with initial 0, maximum 1: surplus releases fail harmlessly. */
           hash_ok(X4P(0xeabb3b), 17, "e24a397fe29e0d13a58e985c34c9f270ea4df765f51431d7d0327adc7423a767");
}

/* ---- State ---- */

/* Set on the UI thread at arm and restore; travel_active interlocked. */
static uint64_t travel_original[2], travel_patched[2];
static int travel_site_patched[2], travel_installed, travel_restored;
static volatile LONG travel_active;
/* The pathing thread's pass counters. */
static uint64_t travel_tick = UINT64_MAX, travel_passes, travel_batches, travel_pass_agents, travel_unmapped;
static uint64_t travel_pass_hash, travel_last_us, travel_max_us;
static unsigned travel_ordinal;
/* Interlocked; the last step of arming or of a batch. */
static volatile LONG64 travel_forwarded, travel_failures;
static const char *travel_stage = "idle";

/* ---- Batch order hash ---- */

/* The order UpdateBatch 0xeaecc0 visits: from the cursor (+0x18), skipping the
 * sentinel (+0x10), for the member count (+8). Saved IDs make it comparable. */
static int travel_hash_batch(unsigned char *batch, uint64_t *hash, uint64_t *agents, uint64_t *unmapped) {
    int ok = 1;
    __try {
        uint64_t members = *(uint64_t *)(batch + 8);
        unsigned char *sentinel = *(unsigned char **)(batch + X4_OFF_PATHING_BATCH_SENTINEL),
                      *node = *(unsigned char **)(batch + X4_OFF_PATHING_BATCH_RESUME_NODE);
        if (!sentinel || members > PATH_DET_CAPACITY) {
            ok = 0;
        }
        for (uint64_t i = 0; ok && i < members; i++) {
            if (node == sentinel) {
                node = *(unsigned char **)(sentinel + 8);
            }
            if (!node || node == sentinel) {
                ok = 0;
                break;
            }
            unsigned char *agent = *(unsigned char **)(node + X4_OFF_PATHING_LIST_NODE_AGENT),
                          *object = agent ? *(unsigned char **)(agent + X4_OFF_NAVIGATION_AGENT_COMPONENT)
                                          : NULL;
            uint64_t runtime = object ? *(uint64_t *)(object + 8) : 0,
                     saved = runtime ? world_identity_lookup(runtime) : 0;
            if (!saved) {
                ++*unmapped;
            }
            *hash = path_det_fnv(*hash, &saved, 8);
            ++*agents;
            node = *(unsigned char **)(node + 8);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = 0;
    }
    return ok;
}

/* ---- Join timing (measurement) ---- */

/* Where the pathing join's time goes (measurement only, QPC; path_release in core/gate.c): the
 * MoveWorker's work before the release (pre), the wait for the pass (wait) and the work after it (post:
 * the stamping, the route drain); inside the wait, the pathing thread's time to its first batch (head),
 * from the first batch to the end of the last (span: the order hashes and the batch jobs, pass_us of them
 * the jobs alone) and after the last batch until the join returned (tail). Last pass's values and sums
 * over every pass (sum_*: per tick as rates). */
static uint64_t travel_first_qpc, travel_last_qpc;
static uint64_t travel_rel_pre_us, travel_rel_wait_us, travel_rel_post_us, travel_head_us, travel_span_us,
        travel_tail_us;
static uint64_t travel_sum_pre_us, travel_sum_wait_us, travel_sum_post_us, travel_sum_head_us,
        travel_sum_span_us, travel_sum_tail_us, travel_sum_pass_us;
static uint64_t travel_qpc_us(uint64_t from, uint64_t to) {
    static LARGE_INTEGER f;
    if (!f.QuadPart) {
        QueryPerformanceFrequency(&f);
    }
    return f.QuadPart && to >= from ? (to - from) * 1000000ull / (uint64_t)f.QuadPart : 0;
}
/* The join's stamps of one pass (path_release): before the release, after the
 * wait, at the end of its post work. */
static void travel_join_timing(uint64_t entered, uint64_t released, uint64_t joined, uint64_t left) {
    travel_rel_pre_us = travel_qpc_us(entered, released);
    travel_rel_wait_us = travel_qpc_us(released, joined);
    travel_rel_post_us = travel_qpc_us(joined, left);
    travel_sum_pre_us += travel_rel_pre_us;
    travel_sum_wait_us += travel_rel_wait_us;
    travel_sum_post_us += travel_rel_post_us;
    if (travel_tick == stats.issued && travel_first_qpc >= released && travel_last_qpc >= travel_first_qpc &&
        joined >= travel_last_qpc) {
        travel_head_us = travel_qpc_us(released, travel_first_qpc);
        travel_span_us = travel_qpc_us(travel_first_qpc, travel_last_qpc);
        travel_tail_us = travel_qpc_us(travel_last_qpc, joined);
        travel_sum_head_us += travel_head_us;
        travel_sum_span_us += travel_span_us;
        travel_sum_tail_us += travel_tail_us;
        travel_sum_pass_us += travel_last_us;
    }
}
/* The pre-release work by part (sums, per tick as rates): the snapshot boundary, the AI
 * schedule, the Gravidar publish, the zone/AI settles, the pilot/firing/cutscene/command-order modules, the
 * tempzone slot, the route drain. */
#define TRAVEL_PRE_PARTS 7u
/* ...and the post work's parts (path_release after the wait): the travel snapshot's splices, an empty part
 * (the removed world trace's boundary), the tempzone grant, the path stamping, the command order's events, the spline routes (sum_post_*_us). */
#define TRAVEL_POST_PARTS 6u
static uint64_t travel_sum_post_part_us[TRAVEL_POST_PARTS], travel_last_post_part_us[TRAVEL_POST_PARTS];
static void travel_post_timing(const LARGE_INTEGER at[TRAVEL_POST_PARTS + 1]) {
    for (unsigned i = 0; i < TRAVEL_POST_PARTS; i++) {
        travel_last_post_part_us[i] =
                at[i].QuadPart && at[i + 1].QuadPart
                        ? travel_qpc_us((uint64_t)at[i].QuadPart, (uint64_t)at[i + 1].QuadPart)
                        : 0;
        travel_sum_post_part_us[i] += travel_last_post_part_us[i];
    }
}
static uint64_t travel_sum_pre_part_us[TRAVEL_PRE_PARTS], travel_last_pre_part_us[TRAVEL_PRE_PARTS];
static void travel_pre_timing(const LARGE_INTEGER at[TRAVEL_PRE_PARTS + 1]) {
    for (unsigned i = 0; i < TRAVEL_PRE_PARTS; i++) {
        travel_last_pre_part_us[i] =
                at[i].QuadPart && at[i + 1].QuadPart
                        ? travel_qpc_us((uint64_t)at[i].QuadPart, (uint64_t)at[i + 1].QuadPart)
                        : 0;
        travel_sum_pre_part_us[i] += travel_last_pre_part_us[i];
    }
}
/* The last pathing join's parts (us), for a per-tick row (PATH_JOIN, measurement): 0
 * when it took less than min_us. */
static int travel_join_row(uint64_t min_us, char *out, size_t capacity) {
    if (travel_rel_pre_us + travel_rel_wait_us + travel_rel_post_us < min_us) {
        return 0;
    }
    static const char *const pre[TRAVEL_PRE_PARTS] = {"trace",   "ai_sched", "gravidar", "settle",
                                                      "modules", "tempzone", "routes"};
    static const char *const post[TRAVEL_POST_PARTS] = {"tsnap", "trace",  "tempzone",
                                                        "stamp", "events", "routes"};
    status_row row = status_begin(out, capacity);
    status_u64(&row, "pre", travel_rel_pre_us);
    status_u64(&row, "wait", travel_rel_wait_us);
    status_u64(&row, "post", travel_rel_post_us);
    status_u64(&row, "head", travel_head_us);
    status_u64(&row, "span", travel_span_us);
    status_u64(&row, "tail", travel_tail_us);
    for (unsigned i = 0; i < TRAVEL_PRE_PARTS && status_fits(&row); i++) {
        status_separate(&row);
        status_append_text(&row, "pre_");
        status_append_text(&row, pre[i]);
        status_append_text(&row, "=");
        status_append_u64(&row, travel_last_pre_part_us[i]);
    }
    for (unsigned i = 0; i < TRAVEL_POST_PARTS && status_fits(&row); i++) {
        status_separate(&row);
        status_append_text(&row, "post_");
        status_append_text(&row, post[i]);
        status_append_text(&row, "=");
        status_append_u64(&row, travel_last_post_part_us[i]);
    }
    return status_end(&row);
}

/* ---- Running a batch inline ---- */

static int travel_payload_ok(const void *payload, const void *body) {
    void *batch = NULL, *fn = NULL;
    uint64_t cleanup = 1;
    return payload && read_local(payload, &batch, 8) &&
           read_local((const unsigned char *)payload + 8, &fn, 8) &&
           read_local((const unsigned char *)payload + 0x20, &cleanup, 8) && batch && fn == body && !cleanup;
}
static int travel_run_inline(travel_job_fn job, void *payload, unsigned char *tls) {
    if (!tls) {
        travel_stage = "tls";
        return 0;
    }
    if (stats.issued != travel_tick) {
        travel_tick = stats.issued;
        travel_ordinal = 0;
        travel_pass_agents = 0;
        travel_pass_hash = 0xcbf29ce484222325ULL;
        ++travel_passes;
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        travel_first_qpc = (uint64_t)now.QuadPart;
    }
    uint64_t hash = travel_pass_hash, agents = 0, unmapped = 0;
    if (!travel_hash_batch(*(unsigned char **)payload, &hash, &agents, &unmapped)) {
        travel_stage = "batch";
        return 0;
    }
    unsigned ordinal = ++travel_ordinal;
    uint64_t saved_time, saved_previous, saved_rng,
            zero = 0, key = lockstep_seed(TRAVEL_DOMAIN, stats.issued, ordinal, 0, 0, 0);
    uint32_t saved_view, zero_view = 0;
    memcpy(&saved_time, tls + X4_OFF_THREAD_STATE_GAME_TIME, 8);
    memcpy(&saved_previous, tls + X4_OFF_THREAD_STATE_PREVIOUS_TIME, 8);
    memcpy(&saved_rng, tls + X4_OFF_THREAD_STATE_RNG_STATE, 8);
    memcpy(&saved_view, tls + X4_OFF_THREAD_STATE_VIEW_SELECTOR, 4);
    LARGE_INTEGER start, end;
    QueryPerformanceCounter(&start);
    __try {
        /* A JobThread never syncs TLS game time and reads the published view. */
        memcpy(tls + X4_OFF_THREAD_STATE_GAME_TIME, &zero, 8);
        memcpy(tls + X4_OFF_THREAD_STATE_PREVIOUS_TIME, &zero, 8);
        memcpy(tls + X4_OFF_THREAD_STATE_VIEW_SELECTOR, &zero_view, 4);
        memcpy(tls + X4_OFF_THREAD_STATE_RNG_STATE, &key, 8);
        job(payload, NULL);
    } __finally {
        memcpy(tls + X4_OFF_THREAD_STATE_GAME_TIME, &saved_time, 8);
        memcpy(tls + X4_OFF_THREAD_STATE_PREVIOUS_TIME, &saved_previous, 8);
        memcpy(tls + X4_OFF_THREAD_STATE_VIEW_SELECTOR, &saved_view, 4);
        memcpy(tls + X4_OFF_THREAD_STATE_RNG_STATE, &saved_rng, 8);
    }
    QueryPerformanceCounter(&end);
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    uint64_t us = frequency.QuadPart
                          ? (uint64_t)((end.QuadPart - start.QuadPart) * 1000000 / frequency.QuadPart)
                          : 0;
    if (ordinal == 1) {
        travel_last_us = 0;
    }
    travel_last_us += us;
    if (travel_last_us > travel_max_us) {
        travel_max_us = travel_last_us;
    }
    travel_last_qpc = (uint64_t)end.QuadPart;
    travel_pass_hash = hash;
    travel_pass_agents += agents;
    travel_unmapped += unmapped;
    ++travel_batches;
    travel_stage = "done";
    return 1;
}

/* ---- The queue wrapper ---- */

static int ppar_on(void);
static int ppar_record(void *payload);   /* determinism/navigation/path_parallel.h */
static int travel_queue_impl(travel_queue_fn queue, const void *job_thunk, const void *body,
                             unsigned char *tls, void *mgr, void *cb, void *payload, unsigned cat,
                             unsigned prio) {
    if (!InterlockedCompareExchange(&travel_active, 0, 0) || !stats.active || boot_phase != 3 ||
        cb != job_thunk || !travel_payload_ok(payload, body)) {
        InterlockedIncrement64(&travel_forwarded);
        return queue(mgr, cb, payload, cat, prio);
    }
    /* native_gate_path_parallel: only recorded here, run from RunPass's barrier wait (path_parallel.h). */
    if (ppar_on()) {
        return ppar_record(payload) ? 0 : queue(mgr, cb, payload, cat, prio);
    }
    /* Nothing has run if inlining refuses; the job is then queued natively. */
    if (!travel_run_inline((travel_job_fn)cb, payload, tls)) {
        InterlockedIncrement64(&travel_failures);
        return queue(mgr, cb, payload, cat, prio);
    }
    return 0;
}
static __attribute__((noinline)) int travel_queue(void *mgr, void *cb, void *payload, unsigned cat,
                                                  unsigned prio) {
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    return travel_queue_impl((travel_queue_fn)(X4P(TRAVEL_QUEUE)), X4P(TRAVEL_JOB_THUNK),
                             X4P(TRAVEL_BATCH_JOB), slots ? (unsigned char *)slots[0] : NULL, mgr, cb,
                             payload, cat, prio);
}

/* ---- Install and restore ---- */

static int travel_swap(unsigned site, uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(site), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(site)), (LONG64)value,
                                                             (LONG64)expected);
    VirtualProtect(X4P(site), 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(site), 8);
    return actual == expected;
}
static int travel_patch_word(unsigned site, unsigned offset, uint64_t original, uint64_t *patched) {
    intptr_t distance = (intptr_t)(thunk + TRAVEL_SLOT) - (intptr_t)(X4P(site) + offset + 4);
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    int32_t relative = (int32_t)distance;
    *patched = original;
    memcpy((unsigned char *)patched + offset, &relative, 4);
    return 1;
}
static void travel_restore(void) {
    if (!travel_installed) {
        return;
    }
    InterlockedExchange(&travel_active, 0);
    const unsigned sites[2] = {TRAVEL_SITE_A, TRAVEL_SITE_B};
    for (unsigned i = 0; i < 2; i++) {
        if (travel_site_patched[i] && travel_swap(sites[i], travel_patched[i], travel_original[i])) {
            travel_site_patched[i] = 0;
        }
    }
    travel_restored = !travel_site_patched[0] && !travel_site_patched[1];
    if (travel_restored) {
        travel_installed = 0;
    }
}
static int travel_arm(void) {
    if (travel_installed) {
        return stats.active; /* Identical rerun after a loading-UI reload. */
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread ||
        !thunk || !path_installed || !(path_options & 1) || !(path_det_mask & PATH_DET_BUDGET_BIT) ||
        !travel_pins() || !thunk_slot_ready(TRAVEL_SLOT)) {
        return 0;
    }
    memcpy(&travel_original[0], X4P(TRAVEL_SITE_A), 8);
    memcpy(&travel_original[1], X4P(TRAVEL_SITE_B), 8);
    if (!travel_patch_word(TRAVEL_SITE_A, 3, travel_original[0], &travel_patched[0]) ||
        !travel_patch_word(TRAVEL_SITE_B, 1, travel_original[1], &travel_patched[1])) {
        return 0;
    }
    travel_installed = 1;
    travel_site_patched[0] = travel_swap(TRAVEL_SITE_A, travel_original[0], travel_patched[0]);
    travel_site_patched[1] =
            travel_site_patched[0] && travel_swap(TRAVEL_SITE_B, travel_original[1], travel_patched[1]);
    if (!travel_site_patched[1]) {
        travel_restore();
        travel_installed = 0;
        return 0;
    }
    InterlockedExchange(&travel_active, 1);
    return 1;
}
/* Other modules' pins over RunPass see X4's two words (fp_patch_view); path_pass.h pins it whole after the
 * arm. */
static int travel_overlaps(const void *source, size_t bytes) {
    if (!travel_installed || !image || !source || !bytes) {
        return 0;
    }
    const unsigned char *p = source;
    return (p < X4P(TRAVEL_SITE_A) + 8 && p + bytes > X4P(TRAVEL_SITE_A)) ||
           (p < X4P(TRAVEL_SITE_B) + 8 && p + bytes > X4P(TRAVEL_SITE_B));
}
static void travel_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!travel_overlaps(source, bytes)) {
        return;
    }
    const unsigned char *p = source;
    for (unsigned i = 0; i < 2; i++) {
        const unsigned char *at = i ? X4P(TRAVEL_SITE_B) : X4P(TRAVEL_SITE_A);
        if (p >= at + 8 || p + bytes <= at) {
            continue;
        }
        const size_t lo = at < p ? (size_t)(p - at) : 0,
                     hi = at + 8 > p + bytes ? (size_t)(p + bytes - at) : 8;
        unsigned char *c = (unsigned char *)copy + (at + lo - p);
        if (!memcmp(c, (const unsigned char *)&travel_patched[i] + lo, hi - lo)) {
            memcpy(c, (const unsigned char *)&travel_original[i] + lo, hi - lo);
        }
    }
}
static int travel_owned(void) {
    return !travel_installed || (*(volatile uint64_t *)(X4P(TRAVEL_SITE_A)) == travel_patched[0] &&
                                 *(volatile uint64_t *)(X4P(TRAVEL_SITE_B)) == travel_patched[1]);
}

/* ---- Status ---- */

static int travel_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", travel_active);
    status_int(&row, "installed", travel_installed);
    status_u64(&row, "tick", travel_tick);
    status_u64(&row, "passes", travel_passes);
    status_uint(&row, "batches", travel_ordinal);
    status_u64(&row, "agents", travel_pass_agents);
    status_hex64(&row, "order", travel_pass_hash);
    status_u64(&row, "pass_us", travel_last_us);
    status_u64(&row, "max_us", travel_max_us);
    status_u64(&row, "total_batches", travel_batches);
    status_u64(&row, "unmapped", travel_unmapped);
    status_i64(&row, "forwarded", travel_forwarded);
    status_int(&row, "restored", travel_restored);
    status_text(&row, "stage", travel_stage);
    status_i64(&row, "failures", travel_failures);
    uint64_t id_hits, id_misses;
    unsigned id_slabs;
    world_id_cache_counts(&id_hits, &id_misses, &id_slabs);
    status_u64(&row, "id_hits", id_hits);
    status_u64(&row, "id_misses", id_misses);
    status_uint(&row, "id_slabs", id_slabs);
    status_u64(&row, "join_pre_us", travel_rel_pre_us);
    status_u64(&row, "join_wait_us", travel_rel_wait_us);
    status_u64(&row, "join_post_us", travel_rel_post_us);
    status_u64(&row, "head_us", travel_head_us);
    status_u64(&row, "span_us", travel_span_us);
    status_u64(&row, "tail_us", travel_tail_us);
    status_u64(&row, "sum_join_pre_us", travel_sum_pre_us);
    status_u64(&row, "sum_join_wait_us", travel_sum_wait_us);
    status_u64(&row, "sum_join_post_us", travel_sum_post_us);
    status_u64(&row, "sum_head_us", travel_sum_head_us);
    status_u64(&row, "sum_span_us", travel_sum_span_us);
    status_u64(&row, "sum_tail_us", travel_sum_tail_us);
    status_u64(&row, "sum_pass_us", travel_sum_pass_us);
    static const char *const parts[TRAVEL_PRE_PARTS] = {"trace",   "ai_sched", "gravidar", "settle",
                                                        "modules", "tempzone", "routes"};
    for (unsigned i = 0; i < TRAVEL_PRE_PARTS && status_fits(&row); i++) {
        status_separate(&row);
        status_append_text(&row, "sum_pre_");
        status_append_text(&row, parts[i]);
        status_append_text(&row, "_us=");
        status_append_u64(&row, travel_sum_pre_part_us[i]);
    }
    static const char *const post_parts[TRAVEL_POST_PARTS] = {"tsnap", "trace",  "tempzone",
                                                              "stamp", "events", "routes"};
    for (unsigned i = 0; i < TRAVEL_POST_PARTS && status_fits(&row); i++) {
        status_separate(&row);
        status_append_text(&row, "sum_post_");
        status_append_text(&row, post_parts[i]);
        status_append_text(&row, "_us=");
        status_append_u64(&row, travel_sum_post_part_us[i]);
    }
    return status_end(&row);
}
