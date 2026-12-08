/* Shape order, part: the file cache lookup, the set of files asked for, keep, the asset manager's entries,
 * and the frames that load synchronously. Keep holds one more reference on each file asked for, so the
 * cache's collector never drops it and a file loads once a session. */

/* Is the file of key in the cache map, searched as X4's lookup searches it? Under the cache's own lock.
 * hold: also take one more reference on the found file, as the builder does, so the collector keeps it.
 * -1: unreadable. */
static int sorder_lookup(unsigned char *cache, unsigned map, uint64_t key, int hold) {
    uint32_t want = (uint32_t)(((key >> 32) & 0xffu) << 24) + (uint32_t)(key & 0xffffffu);
    int found = 0;
    EnterCriticalSection((CRITICAL_SECTION *)cache);
    unsigned char *head = cache + map, *node = NULL, *best = head;
    if (!created_read(head + 8, &node, 8)) {
        found = -1;
    }
    for (unsigned depth = 0; found >= 0 && node && depth < 128; depth++) {
        uint32_t low = 0;
        uint8_t gen = 0;
        unsigned char *next = NULL;
        if (!created_read(node + 0x20, &low, 4) || !created_read(node + 0x24, &gen, 1)) {
            found = -1;
            break;
        }
        if (((uint32_t)gen << 24) + (low & 0xffffffu) < want) {
            if (!created_read(node + 0x10, &next, 8)) {
                found = -1;
            }
        } else {
            best = node;
            if (!created_read(node + 8, &next, 8)) {
                found = -1;
            }
        }
        node = next;
    }
    if (found >= 0 && best != head) {
        uint32_t low = 0;
        uint8_t gen = 0;
        if (!created_read(best + 0x20, &low, 4) || !created_read(best + 0x24, &gen, 1)) {
            found = -1;
        } else {
            found = !(want < ((uint32_t)gen << 24) + (low & 0xffffffu));
        }
    }
    if (found > 0 && hold) {
        unsigned char *file = NULL;
        uint32_t count = 0;
        if (!created_read(best + 0x28, &file, 8) || !file || !created_read(file + 8, &count, 4) || !count) {
            found = -1;
        } else {
            InterlockedIncrement((volatile LONG *)(file + 8));
        }
    }
    LeaveCriticalSection((CRITICAL_SECTION *)cache);
    return found;
}
static int sorder_cached(unsigned char *cache, unsigned map, uint64_t key) {
    return sorder_lookup(cache, map, key, 0);
}
/* The set's slot of a file (inserted when new; NULL when the table is full). */
static uint8_t *sorder_seen_slot(unsigned map, uint64_t key) {
    uint64_t entry = (1ull << 40) | ((uint64_t)(map == 0x70u) << 32) | (((key >> 32) & 0xffu) << 24) |
                     (key & 0xffffffu);
    uint64_t h = entry * 0x9e3779b97f4a7c15ull;
    for (unsigned probe = 0, at = (unsigned)(h >> 48) & (SORDER_SEEN - 1); probe < SORDER_SEEN;
         probe++, at = (at + 1) & (SORDER_SEEN - 1)) {
        if (sorder_seen[at] == entry) {
            return &sorder_seen_flags[at];
        }
        if (!sorder_seen[at]) {
            if (sorder_files >= SORDER_SEEN * 3 / 4) {
                return NULL; /* keep probes short */
            }
            sorder_seen[at] = entry;
            sorder_seen_flags[at] = 0;
            ++sorder_files;
            return &sorder_seen_flags[at];
        }
    }
    return NULL;
}
/* A file the builder got in a synchronous frame, cached or loaded now: counted, and held once with keep. */
static void sorder_note(unsigned char *cache, unsigned map, uint64_t key, int loaded) {
    uint8_t *flags = sorder_seen_slot(map, key);
    if (!flags) {
        if (loaded) {
            ++sorder_first_loads;
        }
        if (sorder_keep_on) {
            ++sorder_held_full;
        }
        return;
    }
    if (loaded) {
        if (*flags & 1u) {
            ++sorder_repeat_loads;
        } else {
            ++sorder_first_loads;
        }
    }
    *flags |= 1u;
    if (sorder_keep_on && !(*flags & 2u)) {
        int held = sorder_lookup(cache, map, key, 1);
        if (held < 0) {
            sorder_fail("hold");
        } else if (held) {
            *flags |= 2u;
            ++sorder_held;
        }
    }
}
/* native_gate_shape_keep, before or after arming: 1 on (references already held stay). */
static int sorder_keep_layout_ok(void);
static int sorder_keep(int on) {
    if (on && !sorder_keep_layout_ok()) {
        sorder_keep_on = 0;
        return 0;
    }
    sorder_keep_on = on != 0;
    return 1;
}
/* The collector's test, the lookup's node field and the builder's reference: the layout keep relies on. */
static int sorder_keep_layout_ok(void) {
    return !memcmp(X4P(SORDER_COLLECT),
                   X4EXPECT(SORDER_COLLECT, sorder_collect_bytes, sizeof(sorder_collect_bytes)),
                   sizeof(sorder_collect_bytes)) &&
           !memcmp(X4P(SORDER_FILE_NODE),
                   X4EXPECT(SORDER_FILE_NODE, sorder_file_node_bytes, sizeof(sorder_file_node_bytes)),
                   sizeof(sorder_file_node_bytes)) &&
           !memcmp(X4P(SORDER_FILE_REF),
                   X4EXPECT(SORDER_FILE_REF, sorder_file_ref_bytes, sizeof(sorder_file_ref_bytes)),
                   sizeof(sorder_file_ref_bytes));
}
/* The asset manager's entry of key, or NULL for a key X4's GetAssetIntern rejects (a type out of range, or
 * an index past the type's table). */
static unsigned char *sorder_entry(const sorder_loader *loader, uint64_t key) {
    uint8_t type = (uint8_t)(key >> 32);
    uint64_t index = key & 0xffffffu, limit = 0;
    unsigned char *entries = NULL;
    if ((uint8_t)(type - 1u) > 0x0eu || !created_read(loader->limits + 8u * type, &limit, 8) ||
        index >= limit) {
        return NULL;
    }
    if (!created_read(loader->manager + ((size_t)type + SORDER_ENTRY_TABLE) * 24u, &entries, 8) || !entries) {
        return NULL;
    }
    return entries + index * SORDER_ENTRY_SIZE;
}
/* Synchronous loads: admitted frames, and the snapshot's boot frames once X4's own loading is over. While
 * the asset manager's loading flag is set, X4 loads synchronously itself (counted boot_native=). */
static int sorder_sync_frame(const sorder_loader *loader) {
    if (!sorder_ready()) {
        return 0;
    }
    if (boot_phase == 3) {
        return 1;
    }
    if (!boot_mode || boot_phase != 2) {
        return 0;
    }
    uint8_t loading = 0;
    if (!loader->manager || !created_read(loader->manager + SORDER_LOADING, &loading, 1)) {
        return 0; /* the original's own path */
    }
    if (loading) {
        ++sorder_boot_native;
        return 0;
    }
    return 1;
}
