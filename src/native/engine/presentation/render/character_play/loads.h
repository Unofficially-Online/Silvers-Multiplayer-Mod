/* Character play, part: the noload measurement, the keep-alive list and the synchronous loads. */

/* ---- No loads, a measurement ---- */

/* With noload: the distinct characters a lookup found absent, and how many of them X4's own load made
 * resident later. Checked every 30 ticks between steps. */
static uint64_t cplay_noload_keys[CPLAY_NOLOAD_KEYS];
static uint8_t cplay_noload_seen[CPLAY_NOLOAD_KEYS];
static unsigned cplay_noload_count, cplay_noload_resident;
static uint64_t cplay_noload_last = UINT64_MAX;
static void cplay_noload_add(uint64_t key) {
    for (unsigned i = 0; i < cplay_noload_count; i++) {
        if (cplay_noload_keys[i] == key) {
            return;
        }
    }
    if (cplay_noload_count < CPLAY_NOLOAD_KEYS) {
        cplay_noload_keys[cplay_noload_count++] = key;
    }
}

/* ---- Keep-alive ---- */

/* native_gate_character_keep: every key this module loaded is asked for again every CPLAY_KEEP_TICKS while it
 * is resident, so X4's expiry does not unload it. The main thread does it between steps, the MoveWorker
 * joined. At most CPLAY_KEEP keys, the oldest replaced. Keys are this process's asset handles and never leave
 * it. */
static int cplay_keep_on;
static uint64_t cplay_keep_keys[CPLAY_KEEP];
static unsigned cplay_keep_count, cplay_keep_next;
static uint64_t cplay_keep_touches, cplay_keep_dropped, cplay_keep_last = UINT64_MAX;
static cplay_get_fn cplay_keep_get; /* X4's GetAssetIntern (a test's own) */
/* MoveWorker: a load just made the key resident. The main thread reads the list only while the MoveWorker is
 * joined. */
static void cplay_keep_add(uint64_t key) {
    if (!cplay_keep_on) {
        return;
    }
    for (unsigned i = 0; i < cplay_keep_count; i++) {
        if (cplay_keep_keys[i] == key) {
            return;
        }
    }
    if (cplay_keep_count < CPLAY_KEEP) {
        cplay_keep_keys[cplay_keep_count++] = key;
        return;
    }
    cplay_keep_keys[cplay_keep_next] = key;
    cplay_keep_next = (cplay_keep_next + 1u) % CPLAY_KEEP;
}

/* ---- Synchronous loads ---- */

/* A failure: the next gate tick stops with why. */
static int cplay_fail(const char *why) {
    cplay_stage = why;
    InterlockedIncrement64(&cplay_failures);
    return 0;
}
/* Admitted frames on the MoveWorker only. */
static int cplay_live(void) {
    return cplay_installed && stats.active && boot_phase == 3 && GetCurrentThreadId() == ui_thread &&
           !InterlockedCompareExchange64(&cplay_failures, 0, 0);
}
/* Key's asset: resident, absent, or a key GetAssetIntern rejects (CPLAY_INVALID); -1 unreadable. */
static int cplay_residency(const sorder_loader *loader, uint64_t key) {
    unsigned char *entry = loader->manager ? sorder_entry(loader, key) : NULL;
    void *asset = NULL;
    if (!entry) {
        return CPLAY_INVALID;
    }
    if (!created_read(entry, &asset, 8)) {
        return -1;
    }
    return asset ? CPLAY_RESIDENT : CPLAY_ABSENT;
}
/* The engine's synchronous load of key, bounded: 1 resident afterwards, 0 ended without it, -1 failed.
 * A failure stops the gate. keep: the key goes on the keep-alive list. */
static int cplay_load(const sorder_loader *loader, uint64_t key, unsigned timeout_ms, uint32_t *spent_us,
                      int keep) {
    if (!loader->queue || !loader->lock || !loader->done) {
        return cplay_fail("loader") - 1;
    }
    LARGE_INTEGER start, now, frequency;
    QueryPerformanceCounter(&start);
    QueryPerformanceFrequency(&frequency);
    EnterCriticalSection(loader->lock);
    uint64_t at = key;
    DWORD waited = WAIT_FAILED;
    if (loader->queue(loader->manager, &at, SORDER_SYNC_FLAGS) & 0xffu) {
        waited = WaitForSingleObject(loader->done, timeout_ms);
    }
    LeaveCriticalSection(loader->lock);
    QueryPerformanceCounter(&now);
    uint64_t us = frequency.QuadPart
                          ? (uint64_t)((now.QuadPart - start.QuadPart) * 1000000 / frequency.QuadPart)
                          : 0;
    *spent_us = us > UINT32_MAX ? UINT32_MAX : (uint32_t)us;
    cplay_load_us += us;
    if (us > cplay_load_max_us) {
        cplay_load_max_us = us;
    }
    if (waited != WAIT_OBJECT_0) {
        return cplay_fail(waited == WAIT_TIMEOUT ? "sync_timeout" : "sync_queue") - 1;
    }
    int after = cplay_residency(loader, key);
    if (after < 0) {
        return cplay_fail("asset_entry") - 1;
    }
    if (after == CPLAY_RESIDENT) {
        ++cplay_loads;
        if (keep) {
            cplay_keep_add(key);
        }
        return 1;
    }
    ++cplay_unloaded;
    return 0;
}
