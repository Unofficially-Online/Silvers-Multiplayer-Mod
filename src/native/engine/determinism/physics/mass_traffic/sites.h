/* Mass traffic, part: the two shared calls (Zone::Move's TryEnter, the MoveWorker's frame-start wait).
 * Each call's displacement points at a slot on a private page near the image; the pins are hashed with the
 * original displacements. Then the two hooks X4 calls through those slots. */

static int32_t mt_disp_to(unsigned site, const void *target) {
    return (int32_t)((intptr_t)target - (intptr_t)(X4P(site) + 6));
}
static int mt_disp_fits(unsigned site, const void *target) {
    intptr_t d = (intptr_t)target - (intptr_t)(X4P(site) + 6);
    return d >= INT32_MIN && d <= INT32_MAX;
}
/* 0 original (the IAT entry), 1 ours (our page slot), -1 anything else. */
static int mt_site_state(unsigned i) {
    unsigned char now[6];
    if (!read_local(X4P(mt_sites[i].rva), now, 6) || now[0] != 0xff || now[1] != 0x15) {
        return -1;
    }
    int32_t d;
    memcpy(&d, now + 2, 4);
    if (d == mt_disp_to(mt_sites[i].rva, X4P(mt_sites[i].iat))) {
        return 0;
    }
    if (mt_page && d == mt_disp_to(mt_sites[i].rva, mt_page + 8 * i)) {
        return 1;
    }
    return -1;
}
/* determinism/attention/region_camera.h: traffic_rows patches Zone::Move */
static int rc_read_original(unsigned rva, unsigned char *copy, unsigned size);
static int mt_pins_ok(void) {
    static unsigned char copy[0x200];
    for (unsigned p = 0; p < MT_PINS; p++) {
        unsigned rva = mt_pins[p].rva, size = mt_pins[p].size;
        if (size > sizeof(copy) || !read_local(X4P(rva), copy, size)) {
            return 0;
        }
        for (unsigned i = 0; i < MT_SITES; i++) {
            unsigned at = mt_sites[i].rva;
            if (at < rva || at + 6 > rva + size) {
                continue;
            }
            if (mt_site_state(i) < 0) {
                return 0;
            }
            int32_t d = mt_disp_to(at, X4P(mt_sites[i].iat));
            memcpy(copy + (at - rva) + 2, &d, 4);
        }
        if (!rc_read_original(rva, copy, size) || !hash_ok(copy, size, mt_pins[p].sha)) {
            return 0;
        }
    }
    return 1;
}
/* One displacement (4 bytes inside one aligned 16-byte block) by CAS. */
static int mt_cas_disp(unsigned site, int32_t expected, int32_t value) {
    unsigned at = site + 2, block = at & ~15u;
    if ((at & 15u) > 12u) {
        return 0;
    }
    unsigned char *p = X4P(block);
    DWORD old, ignored;
    if (!VirtualProtect(p, 16, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    unsigned __int128 current, desired;
    memcpy(&current, (const void *)p, 16);
    desired = current;
    int ok = !memcmp((unsigned char *)&current + (at - block), &expected, 4);
    memcpy((unsigned char *)&desired + (at - block), &value, 4);
    if (ok) {
        ok = __sync_val_compare_and_swap((unsigned __int128 *)p, current, desired) == current;
    }
    VirtualProtect(p, 16, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), p, 16);
    return ok;
}
static unsigned char *mt_page_near(void) {
    uintptr_t at = (uintptr_t)(X4P(MT_TRY_SITE)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, MT_PAGE_SIZE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            int fits = 1;
            for (unsigned i = 0; fits && i < MT_SITES; i++) {
                fits = mt_disp_fits(mt_sites[i].rva, p + 8 * i);
            }
            if (fits) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}

/* ---- The hooks X4 calls ---- */

static void mt_roll(void) {
    if (mt_frame == stats.issued) {
        return;
    }
    mt_frame = stats.issued;
    InterlockedExchange64(&mt_frame_try, 0);
    InterlockedExchange64(&mt_frame_failed, 0);
}
/* Zone::Move's TryEnterCriticalSection(&g_MassTrafficLock). */
static BOOL WINAPI mt_try_enter(CRITICAL_SECTION *lock) {
    BOOL ok = TryEnterCriticalSection(lock);
    if (lock == (CRITICAL_SECTION *)(X4P(MT_LOCK)) && InterlockedCompareExchange(&mt_active, 0, 0) &&
        mt_traffic.mode != MT_OFF && (!boot_mode || boot_phase == 3)) {
        mt_roll();
        InterlockedIncrement64(&mt_try_total);
        InterlockedIncrement64(&mt_frame_try);
        if (!ok) {
            InterlockedIncrement64(&mt_try_failed);
            InterlockedIncrement64(&mt_frame_failed);
            if (!mt_first_skip) {
                mt_first_skip = stats.issued ? stats.issued : 1;
            }
            if (mt_traffic.mode == MT_SYNC && mt_traffic.joins) {
                mt_fail("skipped"); /* every frame after the first join is joined */
            }
        }
    }
    return ok;
}
/* The MoveWorker's frame-start WaitForSingleObject(g_semSimStart, INFINITE). */
static DWORD WINAPI mt_wait(HANDLE handle, DWORD milliseconds) {
    int counted = handle && handle == *(HANDLE volatile *)(X4P(MT_SEM_START));
    if (counted) {
        gate_sim_end();
        rf_worker_end();
        InterlockedIncrement64(&mt_worker_waits);
    }
    DWORD result = WaitForSingleObject(handle, milliseconds);
    if (counted) {
        InterlockedIncrement64(&mt_worker_wakes);
    }
    return result;
}
