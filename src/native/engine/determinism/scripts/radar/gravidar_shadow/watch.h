/* Gravidar shadow, part: the watch (diagnostic, counted only): the lookup's other callers and the verify. */

/* The census (an open window): a lookup by another caller than the refresh, on another thread than the
 * Gravidar thread. */
static int gshadow_on_gthread(void) {
    if (!gshadow_gthread) {
        return 0;
    }
    void **slots = (void **)__readgsqword(0x58);
    return slots && slots[0] == gshadow_gthread;
}
static void gshadow_note(uintptr_t caller, const void *unit) {
    InterlockedIncrement64(&gshadow_entry_calls);
    if (gshadow_on_gthread()) {
        InterlockedIncrement64(&gshadow_own);
        return;
    }
    void *vt = NULL;
    if (unit) {
        memcpy(&vt, unit, 8);
    }
    const int active = unit && vt == gshadow_active_vt;
    InterlockedIncrement64(&gshadow_foreign);
    if (active) {
        InterlockedIncrement64(&gshadow_foreign_active);
    }
    const uint64_t rva = image && caller >= (uintptr_t)image && caller < (uintptr_t)X4P(X4_RVA_IMAGE_END)
                                 ? (uint64_t)X4R(caller)
                                 : 0xffffffffu;
    const LONG64 key = (LONG64)((rva << 3) | path_thread_class()) + 1;
    unsigned h = (unsigned)((rva * 0x9e3779b1u) >> 7) & (GSHADOW_CENSUS - 1u);
    for (unsigned probe = 0; probe < GSHADOW_CENSUS; probe++, h = (h + 1u) & (GSHADOW_CENSUS - 1u)) {
        const LONG64 seen = InterlockedCompareExchange64(&gshadow_census[h].key, key, 0);
        if (seen == 0 || seen == key) {
            InterlockedIncrement64(&gshadow_census[h].calls);
            if (active) {
                InterlockedIncrement64(&gshadow_census[h].active);
            }
            return;
        }
    }
    InterlockedIncrement64(&gshadow_census_full);
}
/* The lookup's entry jumps here: X4's caller's return address is this function's. */
static __attribute__((noinline)) void *gshadow_entry_hook(void *worker, uint64_t id) {
    const uintptr_t caller = (uintptr_t)__builtin_return_address(0);
    void *unit = gshadow_entry_next(worker, id);
    if (*(volatile LONG *)&gshadow_open) {
        gshadow_note(caller, unit);
    }
    return unit;
}
/* After the Gravidar join (MoveWorker; both passes over, the next window not open): each copy on read only
 * whose unit is still its ID's unit, read again and compared. */
static void gshadow_verify(void *worker) {
    if (!gshadow_installed || !worker || !gshadow_windows || gshadow_windows % GSHADOW_VERIFY_EVERY ||
        *(volatile LONG *)&gshadow_open) {
        return;
    }
    LARGE_INTEGER a, b, f;
    QueryPerformanceCounter(&a);
    ++gshadow_verifies;
    AcquireSRWLockShared(&gshadow_lock);
    for (unsigned i = 0; i < GSHADOW_BUCKETS; i++) {
        const gshadow_bucket *bucket = &gshadow_table[i];
        if (bucket->gen != gshadow_gen) {
            continue;
        }
        for (const gshadow_entry *e = bucket->head; e; e = e->next) {
            if (!e->unit || e->written || gshadow_find(e->id, NULL)) {
                continue; /* written, or replaced (pinned) */
            }
            if (gshadow_original(worker, e->id) != e->unit) {
                ++gshadow_verify_gone;
                continue;
            }
            double time[3];
            uint64_t n = 0;
            if (!gshadow_capture(e->unit, time, &n)) {
                ++gshadow_missed;
                if (!gshadow_missed_id) {
                    gshadow_missed_id = e->id;
                }
                continue;
            }
            ++gshadow_verified;
            if (n != e->count || memcmp(time, e->time, 8) || (n && memcmp(gshadow_scratch, e->ids, n * 8))) {
                ++gshadow_missed;
                if (!gshadow_missed_id) {
                    gshadow_missed_id = e->id;
                }
            }
        }
    }
    ReleaseSRWLockShared(&gshadow_lock);
    QueryPerformanceCounter(&b);
    QueryPerformanceFrequency(&f);
    if (f.QuadPart) {
        gshadow_verify_us += (uint64_t)((b.QuadPart - a.QuadPart) * 1000000 / f.QuadPart);
    }
}
