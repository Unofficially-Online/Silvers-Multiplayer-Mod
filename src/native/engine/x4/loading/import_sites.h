/* Verify both entries and retain original bytes for overlapping image reads. */
static int lkey_pins(void) {
    if (!image) {
        snprintf(lkey_why_text, sizeof(lkey_why_text), "pins:image");
        return 0;
    }
    for (unsigned i = 0; i < LKEY_SITES; i++) {
        for (unsigned k = 0; k < lkey_pin_len[i]; k++) {
            if (X4P(lkey_rva[i])[k] !=
                lkey_pin[i][k]) { /* the refusal names the site, the offset and the byte found */
                snprintf(lkey_why_text, sizeof(lkey_why_text), "pins:%s+%x=%02x", lkey_kind_name[i], k,
                         X4P(lkey_rva[i])[k]);
                return 0;
            }
        }
    }
    return 1;
}
/* Other modules' pins: X4's bytes of [rva, rva+size) in copy, where copy holds exactly this
 * module's patch of a site. */
static int lkey_overlaps(const void *source, size_t bytes) {
    if (!lkey_installed || !image) {
        return 0;
    }
    const unsigned char *p = source;
    for (unsigned i = 0; i < LKEY_SITES; i++) {
        const unsigned char *at = X4P(lkey_rva[i]);
        if (p < at + 5 && p + bytes > at) {
            return 1;
        }
    }
    return 0;
}
/* The same by address (fp_patch_view's copies): no image offset, which on 9.00 is not the canonical RVA. */
static void lkey_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!lkey_overlaps(source, bytes)) {
        return;
    }
    const unsigned char *p = source;
    for (unsigned i = 0; i < LKEY_SITES; i++) {
        const unsigned char *at = X4P(lkey_rva[i]);
        if (!(p < at + 5 && p + bytes > at)) {
            continue;
        }
        const size_t lo = at < p ? (size_t)(p - at) : 0,
                     hi = at + 5 > p + bytes ? (size_t)(p + bytes - at) : 5;
        unsigned char *c = (unsigned char *)copy + (at + lo - p);
        if (!memcmp(c, lkey_patched[i] + lo, hi - lo)) {
            memcpy(c, lkey_pin[i] + lo, hi - lo);
        }
    }
}
static unsigned char *lkey_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(LKEY_IMPORT)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            int close_by = 1;
            for (unsigned i = 0; i < LKEY_SITES; i++) {
                const intptr_t d = (intptr_t)p - (intptr_t)(X4P(lkey_rva[i]));
                if (d <= INT32_MIN / 2 || d >= INT32_MAX / 2) {
                    close_by = 0;
                }
            }
            if (close_by) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int lkey_prepare_page(void) {
    if (!lkey_page && !(lkey_page = lkey_alloc_page())) {
        lkey_why = "page";
        lkey_mode = LKEY_OFF;
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(lkey_page, 0x1000, PAGE_READWRITE, &old)) {
        lkey_why = "page";
        lkey_mode = LKEY_OFF;
        return 0;
    }
    memset(lkey_page, 0xcc, 0x1000);
    const void *const entries[LKEY_SITES] = {(const void *)lkey_import_entry,
                                             (const void *)lkey_attention_entry};
    for (unsigned i = 0; i < LKEY_SITES; i++) {
        lstr_abs_jump(lkey_page + LKEY_PAGE_STUB(i), entries[i]);
        memcpy(lkey_page + LKEY_PAGE_TRAMPOLINE(i), lkey_pin[i], lkey_head[i]);
        lstr_abs_jump(lkey_page + LKEY_PAGE_TRAMPOLINE(i) + lkey_head[i], X4P(lkey_rva[i]) + lkey_head[i]);
        const int32_t rel =
                (int32_t)((intptr_t)(lkey_page + LKEY_PAGE_STUB(i)) - (intptr_t)(X4P(lkey_rva[i]) + 5));
        lkey_patched[i][0] = 0xe9;
        memcpy(lkey_patched[i] + 1, &rel, 4);
    }
    if (!VirtualProtect(lkey_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        lkey_why = "page";
        lkey_mode = LKEY_OFF;
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), lkey_page, 0x1000);
    return 1;
}
/* gate.load_keys(mode): 1 on, 2 observe, 0 off. Before the snapshot load, on the frame thread (each
 * entry one aligned 16-byte block: one exchange each). 1: as asked. */
static int lkey_arm(int mode) {
    if (mode == LKEY_OFF) {
        if (lkey_installed) {
            int back = 1;
            for (unsigned i = LKEY_SITES; i-- > 0;) {
                if (memcmp(X4P(lkey_rva[i]), lkey_pin[i], 5) &&
                    !view_cas_bytes(lkey_rva[i], lkey_patched[i], lkey_pin[i], 5)) {
                    back = 0;
                }
            }
            if (!back) {
                lkey_why = "restore";
                return 0;
            }
            lkey_installed = 0;
        }
        lkey_why = "off";
        lkey_mode = LKEY_OFF;
        return 1;
    }
    lkey_mode = mode == LKEY_OBSERVE ? LKEY_OBSERVE : LKEY_ON;
    if (lkey_installed) {
        return 1;
    }
    /* a new install is a new session's load: its own counts and rows */
    for (unsigned i = 0; i < LKEY_SITES; i++) {
        lkey_counts.calls[i] = lkey_counts.drew[i] = 0;
    }
    lkey_counts.imports = lkey_counts.unmapped = lkey_counts.outside = lkey_counts.passed =
            lkey_counts.joiner = lkey_counts.failures = lkey_counts.dropped = lkey_counts.other =
                    lkey_counts.byorder = lkey_counts.early = lkey_counts.early_drew = 0;
    lkey_cid_before = lkey_cid_after = 0;
    lkey_counts.load_thread = 0;
    lkey_counts.set = 0;
    lkey_counts.nrows = 0;
    if (!lkey_pins()) {
        lkey_why = lkey_why_text;
        lkey_mode = LKEY_OFF;
        return 0;
    }
    if (!lkey_prepare_page()) {
        return 0;
    }
    /* installed before the exchanges: another module's pin read meanwhile sees X4's bytes either way */
    lkey_installed = 1;
    for (unsigned i = 0; i < LKEY_SITES; i++) {
        if (!view_cas_bytes(lkey_rva[i], lkey_pin[i], lkey_patched[i], 5)) {
            for (unsigned j = 0; j < i; j++) {
                view_cas_bytes(lkey_rva[j], lkey_patched[j], lkey_pin[j], 5);
            }
            lkey_installed = 0;
            lkey_why = "entry";
            lkey_mode = LKEY_OFF;
            return 0;
        }
    }
    lkey_why = "-";
    return 1;
}
/* At the gate's stop: X4's entries back (the counts stay for the stop's status). */
static void lkey_restore(void) {
    if (lkey_installed) {
        const int mode = lkey_mode;
        lkey_arm(LKEY_OFF);
        if (lkey_installed) {
            lkey_mode = mode;
        }
    }
}
/* 1 while both entries are ours (or the hook is off). */
static int lkey_intact(void) {
    if (!lkey_installed) {
        return 1;
    }
    for (unsigned i = 0; i < LKEY_SITES; i++) {
        if (memcmp(X4P(lkey_rva[i]), lkey_patched[i], 5)) {
            return 0;
        }
    }
    return 1;
}
