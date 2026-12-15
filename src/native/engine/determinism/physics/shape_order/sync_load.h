/* Shape order, part: the builder's file lookups in 'sync'. A missing file is loaded through the engine's
 * own synchronous load, with a bounded wait, before the original runs; the original then builds in place. */

/* The builder's file lookup ('sync'): a missing file is loaded through the
 * engine's synchronous load before the original runs, so the original finds
 * it and builds in place. */
static uint64_t sorder_request_with(sorder_request_fn original, const sorder_loader *loader,
                                    unsigned char *cache, unsigned char *desc, unsigned key_at, unsigned map,
                                    void *r8, void *r9, uint64_t a5, uint64_t a6, uint64_t a7,
                                    unsigned timeout_ms) {
    if (sorder_mode != SORDER_SYNC || !cache || !desc || !sorder_sync_frame(loader)) {
        return original(cache, desc, r8, r9, a5, a6, a7);
    }
    uint64_t key = 0;
    uint8_t null_gen = 0, skip_gen = 0, mark = 0;
    uint32_t null_low = 0, skip_low = 0, low = 0;
    if (!created_read(desc + key_at, &key, 8) || !created_read(X4P(0x2f529dc), &null_gen, 1) ||
        !created_read(X4P(0x2f529d8), &null_low, 4) ||
        !created_read(X4P(X4_RVA_ASSET_HANDLE_INVALID_TYPE), &skip_gen, 1) ||
        !created_read(X4P(0x31beb00), &skip_low, 4)) {
        sorder_fail("request");
        return original(cache, desc, r8, r9, a5, a6, a7);
    }
    ++sorder_requests;
    mark = (uint8_t)(key >> 32);
    low = (uint32_t)key;
    if (mark == null_gen &&
        !((low ^ null_low) & 0xffffffu)) { /* the original's second key, which it loads itself */
        if (!created_read(desc + 0x30, &key, 8)) {
            sorder_fail("request");
            return original(cache, desc, r8, r9, a5, a6, a7);
        }
        mark = (uint8_t)(key >> 32);
        low = (uint32_t)key;
        ++sorder_alt_keys;
    }
    if (mark == skip_gen && !((low ^ skip_low) & 0xffffffu)) {
        ++sorder_passed;
        return original(cache, desc, r8, r9, a5, a6, a7);
    }
    int cached = sorder_cached(cache, map, key);
    if (cached < 0) {
        sorder_fail("cache");
        return original(cache, desc, r8, r9, a5, a6, a7);
    }
    if (cached) {
        ++sorder_cached_hits;
        sorder_note(cache, map, key, 0);
        return original(cache, desc, r8, r9, a5, a6, a7);
    }
    unsigned char *entry = loader->manager ? sorder_entry(loader, key) : NULL;
    void *asset = NULL;
    if (!entry) {
        ++sorder_invalid;
        return original(cache, desc, r8, r9, a5, a6, a7);
    } /* the original's own path (it logs the key) */
    if (!created_read(entry, &asset, 8)) {
        sorder_fail("asset_entry");
        return original(cache, desc, r8, r9, a5, a6, a7);
    }
    if (asset) {
        ++sorder_resident;
        return original(cache, desc, r8, r9, a5, a6, a7);
    } /* loaded, not in the cache: nothing to wait for */
    LARGE_INTEGER start, now, frequency;
    QueryPerformanceCounter(&start);
    QueryPerformanceFrequency(&frequency);
    if (loader->direct) {
        const uint32_t request[4] = {(uint32_t)key, (uint32_t)(key >> 32), SORDER_SYNC_FLAGS,
                                     SORDER_DIRECT_QUEUE};
        loader->direct(loader->manager, request);
        ++sorder_direct;
    } else {
        if (!loader->lock || !loader->done) {
            sorder_fail("loader");
            return original(cache, desc, r8, r9, a5, a6, a7);
        }
        EnterCriticalSection(loader->lock);
        uint64_t at = key;
        DWORD waited = WAIT_FAILED;
        InterlockedExchange64(&sorder_waiting, (LONG64)key); /* step watch */
        if (loader->queue(loader->manager, &at, SORDER_SYNC_FLAGS) & 0xffu) {
            waited = WaitForSingleObject(loader->done, timeout_ms);
        }
        InterlockedExchange64(&sorder_waiting, 0);
        LeaveCriticalSection(loader->lock);
        if (waited != WAIT_OBJECT_0) {
            sorder_fail(waited == WAIT_TIMEOUT ? "sync_timeout" : "sync_queue");
            return original(cache, desc, r8, r9, a5, a6, a7);
        }
    }
    QueryPerformanceCounter(&now);
    uint64_t us = frequency.QuadPart
                          ? (uint64_t)((now.QuadPart - start.QuadPart) * 1000000 / frequency.QuadPart)
                          : 0;
    sorder_load_us += us;
    if (us > sorder_load_max_us) {
        sorder_load_max_us = us;
    }
    cached = sorder_cached(cache, map, key);
    if (cached < 0) {
        sorder_fail("cache");
    } else if (cached) {
        ++sorder_loads;
        if (boot_phase != 3) {
            ++sorder_boot_loads;
        }
        sorder_note(cache, map, key, 1);
    } else {
        ++sorder_unloaded;
    }
    return original(cache, desc, r8, r9, a5, a6, a7);
}
static sorder_loader sorder_native_loader(void) {
    sorder_loader loader = {(sorder_queue_fn)(void *)(X4P(SORDER_QUEUE)),
                            NULL,
                            (CRITICAL_SECTION *)(X4P(SORDER_SYNC_LOCK)),
                            NULL,
                            X4P(SORDER_ASSET_LIMITS),
                            NULL};
    read_local(X4P(SORDER_ASSET_MANAGER), &loader.manager, 8);
    read_local(X4P(SORDER_SYNC_DONE), &loader.done, 8);
    return loader;
}
static sorder_loader sorder_shape_loader(void) {
    sorder_loader loader = sorder_native_loader();
    loader.direct = sorder_direct_allowed() ? sorder_direct_target() : NULL;
    return loader;
}

static uint64_t sorder_shape_request(void *cache, void *desc, void *r8, void *r9, uint64_t a5, uint64_t a6,
                                     uint64_t a7) {
    sorder_loader loader = sorder_shape_loader();
    return sorder_request_with((sorder_request_fn)(void *)(X4P(SORDER_SHAPE_REQUEST)), &loader, cache, desc,
                               0x28u, 0x30u, r8, r9, a5, a6, a7, SORDER_WAIT_MS);
}
static uint64_t sorder_mesh_request(void *cache, void *desc, void *r8, void *r9, uint64_t a5, uint64_t a6,
                                    uint64_t a7) {
    sorder_loader loader = sorder_shape_loader();
    return sorder_request_with((sorder_request_fn)(void *)(X4P(SORDER_MESH_REQUEST)), &loader, cache, desc,
                               0x20u, 0x70u, r8, r9, a5, a6, a7, SORDER_WAIT_MS);
}
