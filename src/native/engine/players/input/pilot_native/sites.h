/* Pilot native, part: pointer compare-and-swap writes into X4, the stock aim's vtable slot and the input
 * object's callback vector (the 16-byte entry patch swap: c_kept_sites.h). */

/* ---- Which pieces a mode uses ---- */

/* Stock mode leaves X4's authority predicate as it is, except with slots 2..N: the patch answers their
 * controllers from their snapshots (players/slots/pilot_slots.h). It leaves the vtable slots as they are. */
static int pnat_patch_used(unsigned i) {
    return pnat_mode != PNAT_MODE_STOCK || pnat_patches[i].rva != PNAT_AUTHORITY_RVA ||
           (pstk_slot_mask & ~1u);
}
static int pnat_routers_used(void) {
    return pnat_mode != PNAT_MODE_STOCK;
}

/* ---- Compare-and-swap writes into X4 ---- */

/* One aligned pointer; protect when its page is read-only. */
static int pnat_swap8(void *slot, void *expected, void *value, int protect) {
    DWORD old = 0, ignored;
    if (((uintptr_t)slot & 7) || (protect && !VirtualProtect(slot, 8, PAGE_READWRITE, &old))) {
        return 0;
    }
    void *actual = InterlockedCompareExchangePointer((void *volatile *)slot, value, expected);
    if (protect) {
        VirtualProtect(slot, 8, old, &ignored);
    }
    return actual == expected;
}
/* ---- The stock aim's vtable slot ---- */

/* PlayerShootController's aim slot (players/input/pilot_stock.h pstk_aim). */
static void **pstk_aim_slot(void) {
    return (void **)(X4B(pnat_base, PSTK_SHOOT_VTABLE) + 8 * PSTK_AIM_SLOT);
}
static int pstk_aim_install(void) {
    if (pstk_aim_installed) {
        return 1;
    }
    if (!pstk_fn.aim || !pnat_swap8(pstk_aim_slot(), (void *)pstk_fn.aim, (void *)pstk_aim, 1)) {
        return 0;
    }
    pstk_aim_installed = 1;
    InterlockedExchange(&pstk_aim_on, 1);
    return 1;
}
static int pstk_aim_uninstall(void) {
    InterlockedExchange(&pstk_aim_on, 0);
    if (!pstk_aim_installed) {
        return 1;
    }
    if (!pnat_swap8(pstk_aim_slot(), (void *)pstk_aim, (void *)pstk_fn.aim, 1)) {
        return 0;
    }
    pstk_aim_installed = 0;
    return 1;
}
static int pstk_aim_intact(void) {
    return pstk_aim_installed && *(void *volatile *)pstk_aim_slot() == (void *)pstk_aim;
}

/* ---- The input object's callback vector ---- */

/* How often value stands in the input object's context callback vector; where: its last entry. */
static unsigned pnat_vector_find(unsigned char *input, void *value, void ***where) {
    void **begin = NULL, **end = NULL, *entry = NULL;
    unsigned found = 0;
    if (!input || !read_local(input + 0x10, &begin, 8) || !read_local(input + 0x18, &end, 8) || !begin ||
        end < begin || end - begin > 256) {
        return 0;
    }
    for (void **p = begin; p < end; p++) {
        if (read_local(p, &entry, 8) && entry == value) {
            ++found;
            if (where) {
                *where = p;
            }
        }
    }
    return found;
}
