/* Physics calls, kept C part: the stubs (bytes of code) on our page, the page search and the switch of a
 * site with every other thread frozen. It stays C until the core offers a page whose first 4 KiB are code
 * and the rest data (RESHAPE CORE-REQUESTS.md, lane render, texture_find); the C module includes it at this
 * spot, the Rust module's shell at its end. */

/* ---- The stubs and their pages ---- */

static unsigned char *phyc_put32(unsigned char *p, const void *target) {
    const int32_t d = (int32_t)((const unsigned char *)target - (p + 4));
    memcpy(p, &d, 4);
    return p + 4;
}
/* The two stubs use no stack. The signal stub leaves SetEvent out while the section is free: a writer owns
 * the section before it reads the count and waits, so a free section means nobody waits. */
static void phyc_write_stubs(unsigned char *page) {
    memset(page, 0xcc, 0x80);
    unsigned char *p = page; /* inc [yields]; pause; ret */
    *p++ = 0x48;
    *p++ = 0xff;
    *p++ = 0x05;
    p = phyc_put32(p, (const void *)&phyc_live->yields);
    *p++ = 0xf3;
    *p++ = 0x90;
    *p++ = 0xc3;
    /* cmp dword [rdi+0xa0],-1; jne set; inc [spared]; mov eax,1; ret; set: inc [signalled]; jmp [SetEvent] */
    p = page + 0x40;
    *p++ = 0x83;
    *p++ = 0xbf;
    *p++ = 0xa0;
    *p++ = 0;
    *p++ = 0;
    *p++ = 0;
    *p++ = 0xff;
    *p++ = 0x75;
    *p++ = 13;
    *p++ = 0x48;
    *p++ = 0xff;
    *p++ = 0x05;
    p = phyc_put32(p, (const void *)&phyc_live->spared);
    *p++ = 0xb8;
    *p++ = 1;
    *p++ = 0;
    *p++ = 0;
    *p++ = 0;
    *p++ = 0xc3;
    *p++ = 0x48;
    *p++ = 0xff;
    *p++ = 0x05;
    p = phyc_put32(p, (const void *)&phyc_live->signalled);
    *p++ = 0xff;
    *p++ = 0x25;
    p = phyc_put32(p, (const void *)&phyc_live->set_event);
}
/* Two pages within a 32-bit displacement of both sites: the stubs, then the slots and the counters. */
static unsigned char *phyc_alloc(void) {
    const uintptr_t base = (uintptr_t)(X4P(phyc_sites[0].rva)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? base - distance : base + distance),
                                            2 * PHYC_PAGE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            int reachable = 1;
            for (unsigned i = 0; i < PHYC_SITES; i++) {
                const intptr_t d = (intptr_t)p - (intptr_t)(X4P(phyc_sites[i].rva));
                if (d <= INT32_MIN + 0x10000 || d >= INT32_MAX - 0x10000) {
                    reachable = 0;
                }
            }
            if (reachable) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}

/* ---- Switching a site, with the other threads suspended ---- */

/* Six bytes from `from` to `to`, only while no other thread stands inside them. */
static int phyc_switch(unsigned i, const unsigned char *from, const unsigned char *to) {
    unsigned char *at = X4P(phyc_sites[i].rva);
    for (unsigned attempt = 0; attempt < 200; attempt++) {
        if (!pmath_freeze()) {
            return 0;
        }
        int clear = 1;
        for (unsigned t = 0; t < pmath_frozen_count; t++) {
            CONTEXT c;
            memset(&c, 0, sizeof(c));
            c.ContextFlags = CONTEXT_CONTROL;
            if (!GetThreadContext(pmath_frozen[t], &c) ||
                (c.Rip > (uintptr_t)at && c.Rip < (uintptr_t)at + 6)) {
                clear = 0;
            }
        }
        if (!clear) {
            pmath_thaw();
            ++phyc_busy;
            Sleep(1);
            continue;
        }
        DWORD old, ignored;
        int ok = 0;
        if (!memcmp(at, from, 6) && VirtualProtect(at, 6, PAGE_EXECUTE_READWRITE, &old)) {
            memcpy(at, to, 6);
            ok = VirtualProtect(at, 6, old, &ignored) && FlushInstructionCache(GetCurrentProcess(), at, 6);
        }
        pmath_thaw();
        return ok;
    }
    return 0;
}
