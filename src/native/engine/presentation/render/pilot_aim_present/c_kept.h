/* Pilot aim present, part kept in C: the dot's call retargeted through a stub on the slots' near page
 * (VirtualProtect, pview_abs_jump, a 4-byte CAS of the call's distance). Included by frame.h at this spot. */

/* The call's 32-bit distance, one atomic write (the call lies over a 16-byte border, inside a cache line);
 * only the frame thread, which this runs on, draws dots. */
static int paimp_dot_site(int on) {
    unsigned char *site = X4B(pnat_base, PAIMP_DOT_CALL);
    DWORD old, ignored;
    if (paimp_dot_installed == on) {
        return 1;
    }
    if (site[0] != 0xe8 || (!pslot_page && !(pslot_page = pslot_alloc_page()))) {
        return 0;
    }
    const LONG stock = (LONG)((intptr_t)(X4B(pnat_base, PAIMP_DOT_PLACE)) - (intptr_t)(site + 5)),
               ours = (LONG)((intptr_t)(pslot_page + PAIMP_DOT_STUB) - (intptr_t)(site + 5));
    if (on) {
        if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READWRITE, &old)) {
            return 0;
        }
        pview_abs_jump(pslot_page + PAIMP_DOT_STUB, (void *)paimp_dot);
        if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
            return 0;
        }
        FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    }
    if (!VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    const int ok = InterlockedCompareExchange((volatile LONG *)(site + 1), on ? ours : stock,
                                              on ? stock : ours) == (on ? stock : ours);
    VirtualProtect(site, 5, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    if (ok) {
        paimp_dot_installed = on;
    }
    return ok;
}
