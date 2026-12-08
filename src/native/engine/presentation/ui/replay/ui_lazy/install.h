/* UI lazy, part: the install, the tick check (stop 170) and the restore.
 * Each target's first bytes jump to an entry stub on our page; its trampoline holds X4's stolen bytes. */

/* ---- Install, check, restore ---- */

/* Trampoline: the stolen bytes, then jmp [rip] back; entry stub (+0x20): jmp [rip] to the C entry. */
static void ul_write_code(unsigned char *p, unsigned i, const unsigned char *stolen) {
    static const unsigned char jmp[6] = {0xff, 0x25, 0, 0, 0, 0};
    memset(p, 0xcc, UL_STUB);
    memcpy(p, stolen, ul_targets[i].stolen);
    void *back = X4P(ul_targets[i].rva) + ul_targets[i].stolen;
    memcpy(p + ul_targets[i].stolen, jmp, 6);
    memcpy(p + ul_targets[i].stolen + 6, &back, 8);
    memcpy(p + 0x20, jmp, 6);
    memcpy(p + 0x26, &ul_entries[i], 8);
}
static int32_t ul_rel(unsigned i) {
    return (int32_t)((intptr_t)(ul_page + UL_STUB * i + 0x20) - (intptr_t)(X4P(ul_targets[i].rva) + 5));
}
/* 0 original (pins), 1 ours, -1 anything else. */
static int ul_state(unsigned i) {
    unsigned char now[5];
    if (!read_local(X4P(ul_targets[i].rva), now, 5)) {
        return -1;
    }
    if (now[0] == 0xe9 && ul_page) {
        int32_t d;
        memcpy(&d, now + 1, 4);
        return d == ul_rel(i) ? 1 : -1;
    }
    return hash_ok(X4P(ul_targets[i].rva), ul_targets[i].pin_size, ul_targets[i].sha) ? 0 : -1;
}
/* 1 when the trampoline and the stub of target i are still the ones we wrote. */
static int ul_code_ok(unsigned i) {
    unsigned char want[UL_STUB], stolen[8];
    memcpy(stolen, ul_page + UL_STUB * i, ul_targets[i].stolen);
    ul_write_code(want, i, stolen);
    return !memcmp(want, ul_page + UL_STUB * i, UL_STUB);
}
/* A page within a 32-bit jump of every target. */
static unsigned char *ul_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(0x420000u)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            int ok = 1;
            for (unsigned i = 0; i < UL_TARGETS && ok; i++) {
                intptr_t d = (intptr_t)p - (intptr_t)(X4P(ul_targets[i].rva) + 5);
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
/* X4's bytes back at the stop; a target no longer ours stays as it is. */
static void ul_restore(void) {
    if (!ul_installed) {
        return;
    }
    for (unsigned i = 0; i < UL_TARGETS; i++) {
        if (!((ul_done >> i) & 1u) || ul_state(i) != 1) {
            continue;
        }
        unsigned char now[5], orig[5];
        read_local(X4P(ul_targets[i].rva), now, 5);
        memcpy(orig, ul_page + UL_STUB * i, 5);
        if (view_cas_bytes(ul_targets[i].rva, now, orig, 5)) {
            ul_done &= ~(1u << i);
        }
    }
    if (!ul_done) {
        ul_installed = 0;
        ul_restored = 1;
        ul_mode = UL_OFF;
    }
}
/* Where lua51_64.dll lies: a call with it on the stack comes from the UI. */
static int ul_lua_module(void) {
    HMODULE lua = GetModuleHandleW(L"lua51_64.dll");
    if (!lua) {
        return 0;
    }
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    if (!read_local(lua, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        !read_local((unsigned char *)lua + dos.e_lfanew, &nt, sizeof(nt))) {
        return 0;
    }
    ul_lua_base = (uintptr_t)lua;
    ul_lua_end = ul_lua_base + nt.OptionalHeader.SizeOfImage;
    return 1;
}
/* Before the snapshot load and the first admitted frame, on the MoveWorker. */
static int ul_arm(int mode) {
    if (ul_installed) {
        return stats.active && ul_mode == mode;
    }
    if (mode != UL_OBSERVE && mode != UL_BLOCK && mode != UL_KEY) {
        ul_stage = "mode";
        return 0;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (!world_identity_installed) {
        ul_stage = "needs";
        return 0;
    }
    for (unsigned i = 0; i < UL_TARGETS; i++) {
        if (ul_state(i) != 0) {
            ul_stage = "pins";
            return 0;
        }
    }
    if (!ul_from_lua_fn && !ul_lua_module()) {
        ul_stage = "lua";
        return 0;
    }
    if (!ul_ring) {
        ul_ring = VirtualAlloc(NULL, sizeof(ul_row_t) * UL_RING, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    }
    if (!ul_page) {
        ul_page = ul_alloc_page();
    }
    if (!ul_ring || !ul_page) {
        ul_stage = "page";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(ul_page, 0x1000, PAGE_READWRITE, &old)) {
        ul_stage = "page";
        return 0;
    }
    for (unsigned i = 0; i < UL_TARGETS; i++) {
        ul_write_code(ul_page + UL_STUB * i, i, X4P(ul_targets[i].rva));
    }
    if (!VirtualProtect(ul_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        ul_stage = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), ul_page, 0x1000);
    memset(ul_lua, 0, sizeof(ul_lua));
    memset(ul_sim, 0, sizeof(ul_sim));
    memset(ul_callers, 0, sizeof(ul_callers));
    ul_callers_full = 0;
    for (unsigned i = 0; i < UL_TARGETS; i++) {
        ul_other[i] = 0;
    }
    ul_blocked = ul_unmapped = ul_unkeyed = 0;
    memset(ul_keyed, 0, sizeof(ul_keyed));
    ul_rows = 0;
    ul_failures = 0;
    ul_restored = 0;
    ul_map_blocked = ul_map_passed = 0;
    ul_display_blocked = ul_display_passed = 0;
    ul_mode = mode;
    ul_installed = 1;
    for (unsigned i = 0; i < UL_TARGETS; i++) {
        unsigned char orig[5], patch[5] = {0xe9};
        int32_t d = ul_rel(i);
        memcpy(orig, X4P(ul_targets[i].rva), 5);
        memcpy(patch + 1, &d, 4);
        if (!view_cas_bytes(ul_targets[i].rva, orig, patch, 5)) {
            ul_stage = "cas";
            ul_restore();
            ul_installed = 0;
            ul_mode = UL_OFF;
            return 0;
        }
        ul_done |= 1u << i;
    }
    ul_stage = "armed";
    return 1;
}
static int ul_owned(void) {
    for (unsigned i = 0; i < UL_TARGETS; i++) {
        if ((ul_done >> i) & 1u && (ul_state(i) != 1 || !ul_code_ok(i))) {
            return 0;
        }
    }
    return 1;
}
/* The tick check: 0 stops with 170 (stage site_changed). */
static int ul_check(void) {
    if (InterlockedCompareExchange64(&ul_failures, 0, 0)) {
        return 0;
    }
    if (!ul_owned()) {
        ul_stage = "site_changed";
        InterlockedIncrement64(&ul_failures);
        return 0;
    }
    return 1;
}
