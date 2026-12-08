/* Camera anchor, part: the view bank and the refill call's stub. */

/* ---- The view bank and the refill call ---- */

/* The camera's translation relative to `key` in the published view bank
 * (entries {key, translation, rows} of 0x50 bytes at bank+0x40; capacity +0x280,
 * 8 = inline; count +0x290), as 0x979ef0 reads it; 0 if none. */
static int camfol_eye(const unsigned char *camera, const void *key, float out[3]) {
    uint32_t index = 0;
    uint64_t capacity = 0, count = 0;
    const unsigned char *entries, *base;
    if (!camera || !key || !read_local(X4P(CAMFOL_VIEW_INDEX), &index, 4) || index > 1) {
        return 0;
    }
    base = camera + X4_OFF_CAMERA_FIRST_BANK_ENTRIES + index * CAMFOL_BANK;
    if (!read_local(base + 0x280, &capacity, 8) || !read_local(base + 0x290, &count, 8) || count > 64) {
        return 0;
    }
    if (capacity == 8) {
        entries = base;
    } else if (!read_local(base, &entries, 8) || !entries) {
        return 0;
    }
    for (uint64_t i = 0; i < count; i++) {
        const void *k = NULL;
        if (!read_local(entries + i * 0x50, &k, 8)) {
            return 0;
        }
        if (k == key) {
            return read_local(entries + i * 0x50 + 0x10, out, 12);
        }
    }
    return 0;
}
/* GetOffset still bases mode 1 on the anchor (the table outside camoff_pins' hash). */
static int camfol_mode_pin(void) {
    uint32_t entry = 0;
    return read_local(X4P(CAMFOL_MODE_TABLE) + 4u * CAMFOL_CHASE_MODE, &entry, 4) &&
           x4_rva900(entry) == CAMFOL_MODE_ANCHOR; /* an RVA of the build */
}
/* The refill (0x979ce0), its GetOffset walk (0x9799f0) and UniverseFrameUpdate's camera-list loop. */
static int camfol_refill_pins(void) {
    return camfol_pins_override ||
           (hash_ok(X4P(CAMFOL_REFILL), 0xdd,
                    "dbcedb05d414d1b42c092b8ac98f15ad81442e524a020496c4a59bf94150c1e7") &&
            hash_ok(X4P(0x9799f0), 0x2f0,
                    "100d13e4f113faad4eb5bf9cddc4737097aebb3596631b33098246717d3b8da4") &&
            hash_ok(X4P(0x9fe55a), 0x32, "e1658b86f806df2d83e4129e52a4d59715d886d7bcc7ed7b686b420a94d709b3"));
}
/* The refill call's rel32: 0 the original, 1 our stub, -1 anything else. */
static int32_t camfol_rel_to(const void *target) {
    return (int32_t)((intptr_t)target - (intptr_t)(X4P(CAMFOL_REFILL_CALL) + 5));
}
/* The refill call's state: 0 X4's call, 1 through our stub, -1 anything else. */
static int camfol_refill_state(void) {
    unsigned char call[5];
    int32_t d;
    if (!read_local(X4P(CAMFOL_REFILL_CALL), call, 5) || call[0] != 0xe8) {
        return -1;
    }
    memcpy(&d, call + 1, 4);
    if (d == camfol_rel_to(X4P(CAMFOL_REFILL))) {
        return 0;
    }
    return camfol_stub && d == camfol_rel_to(camfol_stub) ? 1 : -1;
}
/* UniverseFrameUpdate's refill of one listed camera: ours sees mode 1 for the call. */
static void camfol_refill(unsigned char *camera) {
    camfol_refill_fn original =
            camfol_refill_native ? camfol_refill_native : (camfol_refill_fn)(void *)(X4P(CAMFOL_REFILL));
    if (camfol_applied && !camfol_restored && camfol_chase && camera && camera == camfol_camera) {
        void *anchor = *(void *volatile *)(camera + CAMFOL_ANCHOR);
        LONG prior = *(volatile LONG *)(camera + CAMFOL_MODE);
        if (anchor == camfol_written[0] && prior != CAMFOL_CHASE_MODE &&
            InterlockedCompareExchange((volatile LONG *)(camera + CAMFOL_MODE), CAMFOL_CHASE_MODE, prior) ==
                    prior) {
            original(camera);
            InterlockedCompareExchange((volatile LONG *)(camera + CAMFOL_MODE), prior, CAMFOL_CHASE_MODE);
            InterlockedIncrement64(&camfol_refills);
            return;
        }
        InterlockedIncrement64(&camfol_refill_skips);
    }
    original(camera);
}
/* Our stub page, within a rel32 call of the refill call. */
static unsigned char *camfol_alloc_stub(void) {
    uintptr_t at = (uintptr_t)(X4P(CAMFOL_REFILL_CALL)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            intptr_t d = (intptr_t)p - (intptr_t)(X4P(CAMFOL_REFILL_CALL) + 5);
            if (d >= INT32_MIN + 4096 && d <= INT32_MAX - 4096) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
/* Slot 6, MoveWorker parked: the refill call through our stub. */
static int camfol_patch(void) {
    if (camfol_patched) {
        return camfol_refill_state() == 1;
    }
    if (!camfol_refill_pins() || camfol_refill_state() != 0) {
        return 0;
    }
    if (!camfol_stub) {
        unsigned char *p = camfol_alloc_stub();
        if (!p) {
            return 0;
        }
        static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0};
        void *target = (void *)camfol_refill;
        memcpy(p, jump, 6);
        memcpy(p + 6, &target, 8);
        DWORD old;
        if (!VirtualProtect(p, 4096, PAGE_EXECUTE_READ, &old)) {
            VirtualFree(p, 0, MEM_RELEASE);
            return 0;
        }
        FlushInstructionCache(GetCurrentProcess(), p, 4096);
        camfol_stub = p;
    }
    int32_t e = camfol_rel_to(X4P(CAMFOL_REFILL)), v = camfol_rel_to(camfol_stub);
    if (!view_cas_bytes(CAMFOL_REFILL_CALL + 1, (const unsigned char *)&e, (const unsigned char *)&v, 4)) {
        return 0;
    }
    camfol_patched = 1;
    return 1;
}
static void camfol_unpatch(void) {
    if (!camfol_patched || camfol_unpatched) {
        return;
    }
    if (camfol_refill_state() == 1) {
        int32_t e = camfol_rel_to(camfol_stub), v = camfol_rel_to(X4P(CAMFOL_REFILL));
        camfol_unpatched = view_cas_bytes(CAMFOL_REFILL_CALL + 1, (const unsigned char *)&e,
                                          (const unsigned char *)&v, 4);
    }
}
