/* Macro arena, part kept in C in both builds: the stubs on an own near page (register moves and an
 * absolute jump to the three routes), the rel32 rewrites through view_cas_bytes, the pins, the arming
 * (it allocates the ring, the table, the audit entries and the page), the per-tick check and the
 * restore. The core has no stub with register moves and no rel32 CAS on a call yet
 * (RESHAPE/CORE-REQUESTS.md "macro_arena"). */

static void *const ma_entries[MA_SITES] = {(void *)ma_alloc_entry, (void *)ma_ui_entry,
                                           (void *)ma_free_entry};

/* ---- Sites and stubs ---- */

static void ma_write_stub(unsigned char *p, unsigned i) {
    static const unsigned char regs[6] = {0x4c, 0x89, 0xea, 0x4d, 0x89, 0xf0}; /* mov rdx,r13; mov r8,r14 */
    static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0};
    unsigned n = 0;
    memset(p, 0xcc, MA_STUB);
    if (i == MA_SITE_MACRO) {
        memcpy(p, regs, sizeof(regs));
        n = sizeof(regs);
    }
    memcpy(p + n, jump, sizeof(jump));
    memcpy(p + n + sizeof(jump), &ma_entries[i], 8);
}
static int32_t ma_rel(unsigned i, const void *target) {
    return (int32_t)((intptr_t)target - (intptr_t)(X4P(ma_sites[i].site) + 5));
}
static int ma_state(unsigned i) {
    unsigned char now[5];
    if (!read_local(X4P(ma_sites[i].site), now, 5) || now[0] != 0xe8) {
        return -1;
    }
    int32_t d;
    memcpy(&d, now + 1, 4);
    if (d == ma_rel(i, X4P(ma_sites[i].target))) {
        return 0;
    }
    if (ma_page && d == ma_rel(i, ma_page + MA_STUB * i)) {
        return 1;
    }
    return -1;
}
static int ma_pins(void) {
    for (unsigned i = 0; i < MA_SITES; i++) {
        unsigned char copy[0x20];
        if (ma_state(i) < 0 || !read_local(X4P(ma_sites[i].site) - 0x10, copy, sizeof(copy))) {
            return 0;
        }
        int32_t d = ma_rel(i, X4P(ma_sites[i].target));
        memcpy(copy + 0x11, &d, 4);
        if (!hash_ok(copy, sizeof(copy), ma_sites[i].sha)) {
            return 0;
        }
    }
    return 1;
}
static unsigned char *ma_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(0x900000u)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            int ok = 1;
            for (unsigned i = 0; i < MA_SITES && ok; i++) {
                intptr_t d = (intptr_t)p - (intptr_t)(X4P(ma_sites[i].site) + 5);
                ok = d > INT32_MIN + 0x1000 && d < INT32_MAX - 0x1000;
            }
            if (ok) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int ma_cas(unsigned i, int32_t expected, int32_t value) {
    unsigned char e[4], v[4];
    memcpy(e, &expected, 4);
    memcpy(v, &value, 4);
    return view_cas_bytes(ma_sites[i].site + 1, e, v, 4);
}

/* ---- Arm, check, restore ---- */

/* At stop: the allocation sites. The free route stays (How it works). */
static void ma_restore(void) {
    if (!ma_installed) {
        return;
    }
    for (unsigned i = 0; i < MA_SITES; i++) {
        if (i == MA_SITE_FREE || !((ma_done >> i) & 1u) || ma_state(i) != 1) {
            continue;
        }
        if (ma_cas(i, ma_rel(i, ma_page + MA_STUB * i), ma_rel(i, X4P(ma_sites[i].target)))) {
            ma_done &= ~(1u << i);
        }
    }
    if (!(ma_done & ~(1u << MA_SITE_FREE))) {
        ma_installed = 0;
        ma_restored = 1;
        ma_free_kept = (ma_done >> MA_SITE_FREE) & 1u;
    }
}
/* Before the snapshot load and the first admitted frame, on the MoveWorker; a rerun is accepted. */
static int ma_arm(void) {
    if (ma_installed) {
        return stats.active != 0;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    for (unsigned i = 0; i < MA_SITES; i++) {
        if (ma_state(i) != 0) {
            ma_stage = "pins";
            return 0;
        }
    }
    if (!ma_pins()) {
        ma_stage = "pins";
        return 0;
    }
    if (!ma_ring) {
        ma_ring = VirtualAlloc(NULL, sizeof(ma_row_t) * MA_RING, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    }
    if (!ma_table) {
        ma_table =
                VirtualAlloc(NULL, sizeof(ma_entry_t) * MA_TABLE, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    }
    if (!ma_audit_entries) {
        ma_audit_entries =
                VirtualAlloc(NULL, sizeof(ao_entry_t) * AO_MAX, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    }
    if (!ma_page) {
        ma_page = ma_alloc_page();
    }
    if (!ma_ring || !ma_table || !ma_audit_entries || !ma_page) {
        ma_stage = "page";
        return 0;
    }
    if (!ma_base) {
        ma_base = ma_reserve();
    }
    if (!ma_base) {
        ma_stage = "reserve";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(ma_page, 0x1000, PAGE_READWRITE, &old)) {
        ma_stage = "page";
        return 0;
    }
    for (unsigned i = 0; i < MA_SITES; i++) {
        ma_write_stub(ma_page + MA_STUB * i, i);
    }
    if (!VirtualProtect(ma_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        ma_stage = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), ma_page, 0x1000);
    ma_rows = 0;
    ma_failures = 0;
    ma_restored = 0;
    ma_next_audit = 1;
    ma_installed = 1;
    /* The free route first: no arena pointer exists before it does. */
    for (unsigned i = MA_SITES; i-- > 0;) {
        if (!ma_cas(i, ma_rel(i, X4P(ma_sites[i].target)), ma_rel(i, ma_page + MA_STUB * i))) {
            ma_stage = "cas";
            /* Nothing lives in the arena yet: every site goes back, the free route too. */
            for (unsigned k = 0; k < MA_SITES; k++) {
                if ((ma_done >> k) & 1u &&
                    ma_cas(k, ma_rel(k, ma_page + MA_STUB * k), ma_rel(k, X4P(ma_sites[k].target)))) {
                    ma_done &= ~(1u << k);
                }
            }
            ma_installed = 0;
            return 0;
        }
        ma_done |= 1u << i;
    }
    ma_stage = "armed";
    return 1;
}
static int ma_owned(void) {
    if (!ma_installed) {
        return 1;
    }
    for (unsigned i = 0; i < MA_SITES; i++) {
        if ((ma_done >> i) & 1u) {
            unsigned char want[MA_STUB];
            ma_write_stub(want, i);
            if (ma_state(i) != 1 || memcmp(ma_page + MA_STUB * i, want, MA_STUB)) {
                return 0;
            }
        }
    }
    return 1;
}
static int ma_check(void) {
    if (InterlockedCompareExchange64(&ma_failures, 0, 0)) {
        return 0;
    }
    const char *why = !ma_owned() ? "site_changed" : !ma_pins() ? "block_changed" : NULL;
    if (why) {
        ma_stage = why;
        InterlockedIncrement64(&ma_failures);
        return 0;
    }
    return 1;
}
