/* UI lazy, kept C part of install.h (the Rust build includes it too): our page's trampolines and entry
 * stubs, the patch state of a target, the page near the image. */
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
