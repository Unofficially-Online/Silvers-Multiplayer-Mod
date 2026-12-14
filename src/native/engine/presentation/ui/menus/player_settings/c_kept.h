/* Player settings, part kept in C in both builds: the near page's search, anchored at X4B(pnat_base) as
 * the tests redirect it (the core's CodePage::near anchors at the image: CORE-REQUESTS.md, ui-a block). */

/* A page within rel32 reach of every hooked entry. */
static unsigned char *pss_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4B(pnat_base, 0x500000u)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, PSS_PAGE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            int ok = 1;
            for (unsigned h = 0; h < PSS_HOOKS && ok; h++) {
                intptr_t d = (intptr_t)p - (intptr_t)(X4B(pnat_base, pss_hook_rva(h)) + 5);
                ok = d > INT32_MIN + 0x10000 && d < INT32_MAX - 0x10000;
            }
            if (ok) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
