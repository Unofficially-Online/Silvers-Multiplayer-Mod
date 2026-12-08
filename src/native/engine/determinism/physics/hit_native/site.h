/* Hit native, part: the patched call. Pins, the stub page, install, the per-tick check, restore, arming. */

/* ---- Pins and the stub ---- */

static int hitn_pins(void) {
    if (!hitn_pins_checked) {
        hitn_pins_checked = 1;
        for (unsigned i = 0; i < sizeof(hitn_pins_list) / sizeof(*hitn_pins_list); i++) {
            if (!hash_ok(X4P(hitn_pins_list[i].rva), hitn_pins_list[i].size, hitn_pins_list[i].sha)) {
                hitn_pins_checked = -1;
            }
        }
        uintptr_t kill = 0;
        if (!read_local(X4P(HITN_BULLET_VTABLE) + HITN_KILL_SLOT, &kill, 8) ||
            kill != (uintptr_t)(X4P(HITN_KILL))) {
            hitn_pins_checked = -1;
        }
    }
    return hitn_pins_checked == 1;
}
/* The stub's code: store the bullet in the data page, then jump through the handler slot. */
static int hitn_stub(unsigned char *code, unsigned char *data, unsigned char out[13]) {
    intptr_t store = (intptr_t)data - (intptr_t)(code + 7),
             jump = (intptr_t)(data + 8) - (intptr_t)(code + 13);
    if (store < INT32_MIN || store > INT32_MAX || jump < INT32_MIN || jump > INT32_MAX) {
        return 0;
    }
    int32_t s = (int32_t)store, j = (int32_t)jump;
    out[0] = 0x4c;
    out[1] = 0x89;
    out[2] = 0x35;
    memcpy(out + 3, &s, 4);
    out[7] = 0xff;
    out[8] = 0x25;
    memcpy(out + 9, &j, 4);
    return 1;
}
/* A page within reach of the call's 32-bit displacement. */
static unsigned char *hitn_page_near(unsigned char *site) {
    uintptr_t at = (uintptr_t)site & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, HITN_PAGE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            intptr_t rel = (intptr_t)p - (intptr_t)(site + 5);
            if (rel >= INT32_MIN && rel <= INT32_MAX) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
/* One 16-byte compare-and-swap of the call block: a block someone else changed is never overwritten. */
static int hitn_swap(const unsigned char expected[16], const unsigned char value[16]) {
    unsigned char *p = X4P(HITN_BLOCK);
    DWORD old, ignored;
    if (!VirtualProtect(p, 16, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    unsigned __int128 e, v;
    memcpy(&e, expected, 16);
    memcpy(&v, value, 16);
    int ok = __sync_val_compare_and_swap((unsigned __int128 *)p, e, v) == e;
    VirtualProtect(p, 16, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), p, 16);
    return ok;
}
static int hitn_stub_intact(void) {
    unsigned char want[13], now[13];
    void *handler = NULL;
    return hitn_page && hitn_stub(hitn_page, hitn_page + 0x1000, want) && read_local(hitn_page, now, 13) &&
           !memcmp(want, now, 13) && read_local(hitn_page + 0x1008, &handler, 8) &&
           handler == (void *)hitn_cast;
}

/* ---- Install, check, restore, arm ---- */

static int hitn_install(void) {
    if (hitn_installed) {
        return 1;
    }
    unsigned char now[16];
    if (!read_local(X4P(HITN_BLOCK), now, 16) || memcmp(now, hitn_block_original, 16)) {
        hitn_stage = "block";
        return 0;
    }
    if (!hitn_page && !(hitn_page = hitn_page_near(X4P(HITN_SITE)))) {
        hitn_stage = "page";
        return 0;
    }
    unsigned char stub[13];
    void *handler = (void *)hitn_cast;
    DWORD old;
    if (!hitn_stub(hitn_page, hitn_page + 0x1000, stub)) {
        hitn_stage = "stub";
        return 0;
    }
    memcpy(hitn_page, stub, 13);
    memset(hitn_page + 0x1000, 0, 8);
    memcpy(hitn_page + 0x1008, &handler, 8);
    if (!VirtualProtect(hitn_page, 0x1000, PAGE_EXECUTE_READ, &old) ||
        !FlushInstructionCache(GetCurrentProcess(), hitn_page, 0x1000)) {
        hitn_stage = "protect";
        return 0;
    }
    int32_t rel = (int32_t)((intptr_t)hitn_page - (intptr_t)(X4P(HITN_SITE) + 5));
    memcpy(hitn_block_patched, hitn_block_original, 16);
    memcpy(hitn_block_patched + 2, &rel, 4);
    if (!hitn_swap(hitn_block_original, hitn_block_patched)) {
        hitn_stage = "cas";
        return 0;
    }
    hitn_installed = 1;
    hitn_restored = 0;
    return 1;
}
static int hitn_owned(void) {
    unsigned char now[16];
    return !hitn_installed || (read_local(X4P(HITN_BLOCK), now, 16) && !memcmp(now, hitn_block_patched, 16) &&
                               hitn_stub_intact());
}
static int hitn_check(void) {
    if (!hitn_armed) {
        return 1;
    }
    if (InterlockedCompareExchange64(&hitn_failures, 0, 0)) {
        return 0;
    }
    if (!hitn_owned()) {
        hitn_stage = "site_changed";
        InterlockedIncrement64(&hitn_failures);
        return 0;
    }
    return 1;
}
/* Stop: the site goes back by CAS; a foreign value is left in place. The
 * stub page stays allocated (a call already past the redirect may still be
 * returning through the handler, which then passes through). */
static void hitn_restore(void) {
    InterlockedExchange(&hitn_live, 0);
    if (!hitn_installed) {
        return;
    }
    if (hitn_swap(hitn_block_patched, hitn_block_original)) {
        hitn_installed = 0;
        hitn_restored = 1;
    } else {
        hitn_stage = "restore_foreign";
    }
}
static int hitn_arm(int policy) {
    if (hitn_armed) {
        return policy == hitn_policy && stats.active;
    }
    if (policy < HIT_POLICY_SHOOTER || policy > HIT_POLICY_FIRST || !pilot_armed || !stats.active ||
        stats.issued || GetCurrentThreadId() != ui_thread || !world_identity_installed || !pilot_delay ||
        GetModuleHandleW(L"x4mp_combat.dll") || !hitn_pins()) {
        hitn_stage = "refused";
        return 0;
    }
    hit_reset();
    memset(hitn_table, 0, sizeof(hitn_table));
    hitn_queue_count = 0;
    hitn_ordinal_tick = UINT64_MAX;
    memset(&hitn_owner, 0, sizeof(hitn_owner));
    hitn_owner.tick = UINT64_MAX;
    if (!hitn_install()) {
        return 0;
    }
    hitn_policy = policy;
    hitn_armed = 1;
    hitn_stage = "armed";
    InterlockedExchange(&hitn_live, 1);
    return 1;
}
