/* Tempzone order, kept C until a later part: parking the slot before the pass, granting after the join.
 * Included by the C module (determinism/navigation/tempzone_order.h) and by the Rust shell (rust.h). */

/* ---- Parking and granting ---- */

/* MoveWorker, the pathing thread idle, right before the pass is released. */
static int tz_before_release(void) {
    if (!tz_installed || !InterlockedCompareExchange(&tz_active, 0, 0)) {
        return 1;
    }
    InterlockedExchange64(&tz_noted, 0);
    ++tz_passes;
    if (tz_record) {
        tz_record_sweep(
                0); /* a fixed point of every step: zones now in their sector or destroyed leave the record */
    }
    if (tz_mode != TZ_ORDER) {
        return 1;
    }
    if (tz_blocked) {
        tz_stage = "unjoined";
        return 0;
    }
    CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(X4P(TZ_LOCK));
    volatile LONG *flag = (volatile LONG *)(X4P(TZ_FLAG));
    volatile int64_t *zone = (volatile int64_t *)(X4P(TZ_ZONE));
    EnterCriticalSection(lock);
    LONG pending = *flag;
    /* RunPass's clear, here so that RunPass finds the slot parked; with tz_live once the zone is live. */
    if (pending && *zone && tz_is_active((const unsigned char *)*zone)) {
        if (tz_live && !tz_active_view((const unsigned char *)*zone)) {
            ++tz_live_early;
        }
        int64_t held = *zone;
        *zone = 0;
        tz_release_ref(&held);
        InterlockedExchange(flag, 0);
        pending = 0;
        ++tz_cleared;
    }
    tz_open = !pending;
    if (tz_open) {
        ++tz_opens;
    }
    /* park: the flag set and the slot empty, so every request of the pass takes the create=0 lookup */
    tz_saved_flag = pending;
    tz_saved_zone = (uint64_t)*zone;
    *zone = 0;
    InterlockedExchange(flag, 1);
    tz_blocked = 1;
    ++tz_blocks;
    LeaveCriticalSection(lock);
    return 1;
}
/* Puts a parked slot back (after the join, or at a stop); 0 when a job or other code changed it meanwhile. */
static int tz_unpark(void) {
    if (!tz_blocked) {
        return 1;
    }
    CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(X4P(TZ_LOCK));
    volatile LONG *flag = (volatile LONG *)(X4P(TZ_FLAG));
    volatile int64_t *zone = (volatile int64_t *)(X4P(TZ_ZONE));
    EnterCriticalSection(lock);
    int intact = *flag == 1 && !*zone;
    if (intact) {
        *zone = (int64_t)tz_saved_zone;
        InterlockedExchange(flag, tz_saved_flag);
    }
    tz_blocked = 0;
    LeaveCriticalSection(lock);
    return intact;
}
static uint64_t tz_candidate_key(const tz_candidate_t *c, unsigned *klass) {
    uint64_t key = c->runtime ? world_identity_key(c->runtime, klass) : 0;
    if (!key) {
        *klass = WORLD_KEY_NONE;
        ++tz_unmapped;
        key = c->runtime;
    } /* sectors come from the save: the runtime ID is the same */
    return key;
}
static int tz_before(uint64_t ka, const tz_candidate_t *a, uint64_t kb, const tz_candidate_t *b) {
    if (ka != kb) {
        return ka < kb;
    }
    for (unsigned i = 0; i < 3; i++) {
        if (a->position[i] != b->position[i]) {
            return a->position[i] < b->position[i];
        }
    }
    return a->site < b->site;
}
/* The winning job's create=1 request, on the MoveWorker under the slot lock (0xe9108a..0xe911d7);
 * tls is the MoveWorker's TLS block (game time +0x300, word +0x318). */
static void tz_grant(unsigned char *tls, const tz_candidate_t *c, uint64_t key, unsigned klass, tz_row_t *r) {
    tz_context_t context;
    int64_t made = 0;
    uint64_t position_bits = ((uint64_t)c->position[0] << 32) | c->position[1];
    tz_context_enter(&context, tls,
                     lockstep_seed(TZ_DOMAIN, stats.issued, key, position_bits, c->position[2], klass));
    __try {
        tz_original()(c->sector, &made, c->position, 1);
    } __finally {
        tz_context_leave(&context);
    }
    r->draws = actor_all_steps(context.seed, context.exit);
    if (r->draws) {
        ++tz_drew;
    }
    ++tz_granted;
    if (!made) {
        return;
    }
    read_local((unsigned char *)made + 8, &r->zone, 8);
    r->active = (uint8_t)tz_is_active(
            (unsigned char *)made); /* with tz_live: in its sector already (a zone found) */
    if (!r->active) {
        /* a new zone: pending in the slot (with a reference of its own) until it is active */
        volatile int64_t *zone = (volatile int64_t *)(X4P(TZ_ZONE));
        int64_t old = *zone;
        tz_addref((unsigned char *)made);
        *zone = made;
        InterlockedExchange((volatile LONG *)(X4P(TZ_FLAG)), 1);
        ++tz_stored;
        if (old) {
            tz_release_ref(&old);
        }
    } else {
        ++tz_found;
    }
    tz_release_ref(&made);
}
/* tz_live: a noted request asked again against its sector's live zones, in the jobs' context (TLS game
 * time 0, as the stock job lookups stamp a found zone's use). tls: the MoveWorker's TLS block (NULL: no TLS
 * change). FindZoneAt adds no reference. 1: inside a live zone of this sector of a kind the stock lookup
 * takes, so a client whose view already showed that zone found it and made no request. */
static int tz_live_covered_by(unsigned char *tls, const tz_candidate_t *c) {
    tz_zone_at_fn zone_at = tz_zone_at();
    float position[4] __attribute__((aligned(16))); /* an aligned copy, as the native callers pass a vector */
    int64_t found = 0;
    uint64_t saved_time = 0;
    const uint64_t zero_time = 0;
    if (!zone_at || !c->sector) {
        return 0;
    }
    memcpy(position, c->position, sizeof(position));
    if (tls) {
        memcpy(&saved_time, tls + X4_OFF_THREAD_STATE_GAME_TIME, 8);
        memcpy(tls + X4_OFF_THREAD_STATE_GAME_TIME, &zero_time, 8);
    }
    __try {
        zone_at(c->sector, &found, position);
    } __finally {
        if (tls) {
            memcpy(tls + X4_OFF_THREAD_STATE_GAME_TIME, &saved_time, 8);
        }
    }
    ++tz_live_checks;
    if (!found || tz_live_sector((const unsigned char *)found) != c->sector) {
        return 0;
    }
    if (!tz_zone_kind_ok((unsigned char *)found)) {
        ++tz_live_kinds;
        return 0;
    }
    ++tz_live_covered;
    return 1;
}
/* The request a pass grants: the smallest noted one by (sector key, position bits, site), and the digest of
 * the set it was chosen from. With tz_live (and no overflow) the requests inside a live zone are left out. */
typedef struct {
    unsigned index; /* into tz_candidates; UINT_MAX: none left */
    unsigned klass;
    uint64_t key;
    uint64_t set;
    unsigned kept;
} tz_choice_t;
static void tz_choose(unsigned char *tls, LONG64 noted, tz_choice_t *choice) {
    const int filter = tz_live && noted <= (LONG64)TZ_CANDIDATES;
    unsigned count = TZ_CANDIDATES;
    if (noted < (LONG64)TZ_CANDIDATES) {
        count = (unsigned)noted;
    }
    memset(choice, 0, sizeof(*choice));
    choice->index = UINT_MAX;
    choice->klass = WORLD_KEY_NONE;
    for (unsigned i = 0; i < count; i++) {
        const tz_candidate_t *candidate = &tz_candidates[i];
        unsigned klass = WORLD_KEY_NONE;
        uint64_t key = tz_candidate_key(candidate, &klass);
        /* tz_live: a request inside a live zone came from this client's older view: left out everywhere. */
        if (filter && tz_live_covered_by(tls, candidate)) {
            continue;
        }
        ++choice->kept;
        uint64_t position_bits = ((uint64_t)candidate->position[0] << 32) | candidate->position[1];
        choice->set += lockstep_mix(
                lockstep_seed(TZ_DOMAIN, key, position_bits, candidate->position[2], candidate->site, 0));
        if (choice->index == UINT_MAX ||
            tz_before(key, candidate, choice->key, &tz_candidates[choice->index])) {
            choice->index = i;
            choice->key = key;
            choice->klass = klass;
        }
    }
}
/* tz_live, every request of the pass inside a live zone: nothing to grant. Only a client whose view lagged
 * notes such requests, so this row is its own (n: its requests); grant and wait rows are alike everywhere. */
static void tz_append_covered(LONG64 noted) {
    tz_row_t row;
    memset(&row, 0, sizeof(row));
    row.tick = stats.issued;
    row.kind = TZ_ROW_COVERED;
    row.thread = PATH_THREAD_MOVEWORKER;
    row.klass = WORLD_KEY_NONE;
    row.n = (uint32_t)(noted > UINT32_MAX ? UINT32_MAX : noted);
    tz_append(&row);
}
/* MoveWorker after the join and the drained late splices: the slot back, then at most one grant. */
static int tz_after_join_with(unsigned char *tls) {
    if (!tz_blocked) {
        return 1;
    }
    if (!tz_unpark()) {
        tz_stage = "slot_changed";
        return 0;
    }
    LONG64 noted = InterlockedCompareExchange64(&tz_noted, 0, 0);
    if (noted <= 0) {
        return 1;
    }
    const int overflow = noted > (LONG64)TZ_CANDIDATES;
    tz_choice_t choice;
    tz_choose(tls, noted, &choice);
    tz_requests += (uint64_t)noted;
    if ((uint64_t)noted > tz_max) {
        tz_max = (uint64_t)noted;
    }
    if (choice.index == UINT_MAX) {
        tz_append_covered(noted);
        return 1;
    }
    const tz_candidate_t *candidate = &tz_candidates[choice.index];
    /* The row's count: the requests the grant chose from (the same everywhere with tz_live), else all. */
    LONG64 counted = noted;
    if (tz_live && !overflow) {
        counted = (LONG64)choice.kept;
    }
    tz_row_t row;
    memset(&row, 0, sizeof(row));
    row.tick = stats.issued;
    row.sector = choice.key;
    row.klass = (uint8_t)choice.klass;
    row.site = candidate->site;
    row.thread = PATH_THREAD_MOVEWORKER;
    row.n = (uint32_t)(counted > UINT32_MAX ? UINT32_MAX : counted);
    row.set = choice.set;
    memcpy(row.position, candidate->position, 12);
    int waits = !tz_open || overflow;
    if (!waits) {
        /* the sector still the one noted (its runtime ID unchanged) */
        uint64_t runtime = 0;
        waits = !candidate->sector || !read_local((unsigned char *)candidate->sector + 8, &runtime, 8) ||
                runtime != candidate->runtime;
    }
    if (waits) {
        if (overflow) {
            ++tz_overflow;
        } else if (tz_open) {
            ++tz_gone;
        }
        ++tz_waits;
        row.kind = TZ_ROW_WAIT;
        tz_append(&row);
        return 1;
    }
    CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(X4P(TZ_LOCK));
    int done = 0;
    EnterCriticalSection(lock);
    __try {
        int slot_free = !*(volatile LONG *)(X4P(TZ_FLAG)) && !*(volatile int64_t *)(X4P(TZ_ZONE));
        if (slot_free) {
            tz_grant(tls, candidate, choice.key, choice.klass, &row);
            row.kind = TZ_ROW_GRANT;
        } else {
            ++tz_waits;
            row.kind = TZ_ROW_WAIT;
        }
        done = 1;
    } __finally {
        LeaveCriticalSection(lock);
        if (!done) {
            tz_stage = "grant_exception";
            InterlockedIncrement64(&tz_failures);
        }
    }
    tz_append(&row);
    return 1;
}
