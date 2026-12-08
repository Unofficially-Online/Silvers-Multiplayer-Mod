/* Gravidar wide, part: 'wide', kept lists applied after the last pair check (in no session), and the pins and
 * call site both modes check. */

#ifndef GWIDE_OWN_PLATFORM
/* The kept lists, in vector order, with the native apply; late counts those kept past a later group's call.
 */
static void gwide_flush(void *worker, unsigned index) {
    unsigned n = gwide_pending;
    gwide_pending = 0;
    gwide_record = NULL;
    if (!n) {
        return;
    }
    for (unsigned i = 0; i < n; i++) {
        if (gwide_indices[i] < index) {
            ++gwide_late;
        }
    }
    int done = 0;
    __try {
        for (unsigned i = 0; i < n; i++) {
            gwide_native()(worker, gwide_lists[i]);
        }
        done = 1;
    } __finally {
        if (!done) {
            gwide_fail("apply_exception");
        }
    }
    ++gwide_flushes;
}
/* Gravidar thread, the scan's wide-list apply of one group (ret: the native return address). */
static void gwide_run(uintptr_t ret, void *worker, void *list) {
    if (!InterlockedCompareExchange(&gwide_active, 0, 0)) {
        /* Stopped inside a scan: its kept lists first, other lists are dropped. */
        if (gwide_pending) {
            uintptr_t groups[2];
            unsigned index = 0;
            if (gwide_record_of((const unsigned char *)worker, (unsigned char *)list - GWIDE_WIDE, groups,
                                &index) == gwide_record &&
                index > gwide_last) {
                gwide_flush(worker, index);
            } else {
                gwide_pending = 0;
                gwide_record = NULL;
            }
        }
        gwide_native()(worker, list);
        return;
    }
    DWORD error = GetLastError();
    ++gwide_calls;
    unsigned char *group = (unsigned char *)list - GWIDE_WIDE;
    uintptr_t groups[2] = {0, 0}, entries[2] = {0, 0};
    unsigned index = 0;
    int native = ret == (uintptr_t)(X4P(GWIDE_SITE) + 5);
    const unsigned char *record =
            native ? gwide_record_of((const unsigned char *)worker, group, groups, &index) : NULL;
    const char *why = !native                                                             ? "return"
                      : !record                                                           ? "group"
                      : !gwide_vector(list, GWIDE_ENTRY, GWIDE_GROUPS_MAX * 16u, entries) ? "list"
                      : gwide_pending && (record != gwide_record || index <= gwide_last)  ? "stale"
                                                                                          : NULL;
    if (why) {
        gwide_fail(why);
        gwide_pending = 0;
        gwide_record = NULL; /* kept lists of another scan are never applied */
        SetLastError(error);
        gwide_native()(worker, list);
        return;
    }
    if (entries[1] != entries[0]) {
        if (gwide_pending == GWIDE_PENDING) {
            gwide_fail("overflow");
            gwide_flush(worker, index);
            SetLastError(error);
            gwide_native()(worker, list);
            return;
        }
        gwide_indices[gwide_pending] = index;
        gwide_lists[gwide_pending++] = list;
        gwide_record = record;
        gwide_last = index;
        ++gwide_kept;
        gwide_entries += (entries[1] - entries[0]) / GWIDE_ENTRY;
        if (gwide_pending > gwide_max) {
            gwide_max = gwide_pending;
        }
    } else {
        if (gwide_pending) {
            gwide_last = index;
        }
        ++gwide_direct;
        SetLastError(error);
        gwide_native()(worker, list);
        error = GetLastError();
    }
    /* The last group with entries: every pair check of this scan has run. */
    int last = 1;
    for (uintptr_t at = (uintptr_t)group + GWIDE_GROUP; at < groups[1]; at += GWIDE_GROUP) {
        uintptr_t lists[6];
        if (!read_local((const void *)(at + GWIDE_NEAR), lists, sizeof(lists))) {
            gwide_fail("groups");
            break;
        }
        if (lists[0] != lists[1] || lists[3] != lists[4]) {
            last = 0;
            break;
        }
    }
    if (last && gwide_pending) {
        SetLastError(error);
        gwide_flush(worker, index);
        error = GetLastError();
    }
    SetLastError(error);
}
/* noinline: the return address read is the native caller's (entered by jmp from the thunk). */
static __attribute__((noinline)) void gwide_apply(void *worker, void *list) {
    gwide_run((uintptr_t)__builtin_return_address(0), worker, list);
}

/* ---- Pins and the call site ---- */

/* 'sort': Run (the barrier), PublishResults and the address lookup that the restored order serves. */
static int gwide_sort_pinned(void) {
    return hash_ok(X4P(GWIDE_RUN), 4686,
                   "7fdbcc2998badaec41dea9b363938be23b24be94c881eb74c203cfd899be342c") &&
           hash_ok(X4P(GWIDE_PUBLISH), 317,
                   "89362a2325ff0149e2e41e08628ad92eb2405e592c3dfc6f3e3e148667399daa") &&
           hash_ok(X4P(GWIDE_LOWER_BOUND), 0x5f,
                   "45fbf6485a43a66d4a6db2c749662b3da0ef279a7d63d43e86f58459e4f55d0f");
}
static int gwide_pinned(void) {
    return hash_ok(X4P(GWIDE_SCAN), GWIDE_SITE - GWIDE_SCAN, GWIDE_HEAD_SHA) &&
           hash_ok(X4P(GWIDE_SITE) + 5, GWIDE_SCAN_END - GWIDE_SITE - 5, GWIDE_TAIL_SHA) &&
           hash_ok(X4P(GWIDE_APPLY), GWIDE_APPLY_SIZE, GWIDE_APPLY_SHA);
}
/* The rel32 at site+1 sits inside one 64-byte line: one locked CAS. */
static int gwide_swap(int32_t expected, int32_t value) {
    unsigned char *rel = X4P(GWIDE_SITE) + 1;
    DWORD old, ignored;
    if (((uintptr_t)rel & 63) > 60 || !VirtualProtect(rel, 4, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    int32_t actual = (int32_t)InterlockedCompareExchange((volatile LONG *)rel, (LONG)value, (LONG)expected);
    VirtualProtect(rel, 4, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(GWIDE_SITE), 5);
    return actual == expected;
}
static int gwide_prepare(void) {
    unsigned char call[5];
    int32_t rel;
    if (!read_local(X4P(GWIDE_SITE), call, 5) || call[0] != 0xe8) {
        return 0;
    }
    memcpy(&rel, call + 1, 4);
    if ((uintptr_t)(X4P(GWIDE_SITE) + 5) + (intptr_t)rel != (uintptr_t)(X4P(GWIDE_APPLY))) {
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + GWIDE_THUNK) - (intptr_t)(X4P(GWIDE_SITE) + 5);
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    gwide_original_rel = rel;
    gwide_patched_rel = (int32_t)distance;
    return 1;
}
static int gwide_owned(void) {
    int32_t rel = 0;
    if (!gwide_installed) {
        return 1;
    }
    memcpy(&rel, X4P(GWIDE_SITE) + 1, 4);
    return rel == gwide_patched_rel;
}
#endif
