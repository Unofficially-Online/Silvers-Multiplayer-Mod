/* Faction present, part: pins and the three entries' installs. */

/* ---- Pins and the three entries' installs ---- */

/* The pinned bytes of this build, and the table's address in the lookup. */
static int fpres_pins(void) {
    int32_t rel = 0;
    if (!pnat_base) {
        return 0;
    }
    for (unsigned i = 0; i < FPRES_PINS; i++) {
        if (memcmp(X4B(pnat_base, fpres_pin_table[i].rva), fpres_pin_table[i].bytes,
                   fpres_pin_table[i].size)) {
            return 0;
        }
    }
    memcpy(&rel, X4B(pnat_base, 0x19897au), 4);
    return X4REL(0x19897eu, rel) == FPRES_TABLE;
}
/* The entry of "known to" through the near page's stub; its first two instructions on a trampoline, the
 * short jump of the second as a near one to the same place. */
static int fpres_known_install(void) {
    DWORD old, ignored;
    int32_t rel = 0;
    if (fpres_known_installed) {
        return 1;
    }
    if (!pslot_page && !(pslot_page = pslot_alloc_page())) {
        fpres_why = "page";
        return 0;
    }
    if (!hash_ok(X4B(pnat_base, FPRES_KNOWN), FPRES_KNOWN_SIZE, FPRES_KNOWN_SHA) ||
        memcmp(X4B(pnat_base, FPRES_KNOWN), fpres_known_head, sizeof(fpres_known_head))) {
        fpres_why = "known_pin";
        return 0;
    }
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        fpres_why = "protect";
        return 0;
    }
    pview_abs_jump(pslot_page + FPRES_KNOWN_STUB, (void *)fpres_known_to);
    {
        unsigned char *t = pslot_page + FPRES_KNOWN_TRAMPOLINE;
        memcpy(t, fpres_known_head, 4);
        t[4] = 0x0f;
        t[5] = 0x85;
        rel = (int32_t)((intptr_t)(X4B(pnat_base, FPRES_KNOWN_YES)) - (intptr_t)(t + 10));
        memcpy(t + 6, &rel, 4);
        pview_abs_jump(t + 10, X4B(pnat_base, FPRES_KNOWN) + sizeof(fpres_known_head));
    }
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        fpres_why = "protect";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    rel = (int32_t)((intptr_t)(pslot_page + FPRES_KNOWN_STUB) - (intptr_t)(X4B(pnat_base, FPRES_KNOWN) + 5));
    fpres_known_patched[0] = 0xe9;
    memcpy(fpres_known_patched + 1, &rel, 4);
    if (!pview_cas(FPRES_KNOWN, fpres_known_head, fpres_known_patched, 5)) {
        fpres_why = "known_entry";
        return 0;
    }
    fpres_known_installed = 1;
    return 1;
}
/* The entry of the character lookup through the near page's stub, its first instruction on a trampoline. */
static int fpres_cast_install(void) {
    DWORD old, ignored;
    int32_t rel = 0;
    if (fpres_cast_installed) {
        return 1;
    }
    if (!pslot_page && !(pslot_page = pslot_alloc_page())) {
        fpres_why = "page";
        return 0;
    }
    if (!hash_ok(X4B(pnat_base, FPRES_CAST), FPRES_CAST_SIZE, FPRES_CAST_SHA) ||
        memcmp(X4B(pnat_base, FPRES_CAST), fpres_cast_head, sizeof(fpres_cast_head))) {
        fpres_why = "cast_pin";
        return 0;
    }
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        fpres_why = "protect";
        return 0;
    }
    pview_abs_jump(pslot_page + FPRES_CAST_STUB, (void *)fpres_cast);
    memcpy(pslot_page + FPRES_CAST_TRAMPOLINE, fpres_cast_head, sizeof(fpres_cast_head));
    pview_abs_jump(pslot_page + FPRES_CAST_TRAMPOLINE + sizeof(fpres_cast_head),
                   X4B(pnat_base, FPRES_CAST) + sizeof(fpres_cast_head));
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        fpres_why = "protect";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    rel = (int32_t)((intptr_t)(pslot_page + FPRES_CAST_STUB) - (intptr_t)(X4B(pnat_base, FPRES_CAST) + 5));
    fpres_cast_patched[0] = 0xe9;
    memcpy(fpres_cast_patched + 1, &rel, 4);
    if (!pview_cas(FPRES_CAST, fpres_cast_head, fpres_cast_patched, 5)) {
        fpres_why = "cast_entry";
        return 0;
    }
    fpres_cast_installed = 1;
    return 1;
}
/* The entry of the info test through the near page's stub, its first two instructions on a trampoline. */
static int fpres_info_install(void) {
    DWORD old, ignored;
    int32_t rel = 0;
    if (fpres_info_installed) {
        return 1;
    }
    if (!pslot_page && !(pslot_page = pslot_alloc_page())) {
        fpres_why = "page";
        return 0;
    }
    if (!hash_ok(X4B(pnat_base, FPRES_INFO), FPRES_INFO_SIZE, FPRES_INFO_SHA) ||
        memcmp(X4B(pnat_base, FPRES_INFO), fpres_info_head, sizeof(fpres_info_head))) {
        fpres_why = "info_pin";
        return 0;
    }
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        fpres_why = "protect";
        return 0;
    }
    pview_abs_jump(pslot_page + FPRES_INFO_STUB, (void *)fpres_info);
    memcpy(pslot_page + FPRES_INFO_TRAMPOLINE, fpres_info_head, sizeof(fpres_info_head));
    pview_abs_jump(pslot_page + FPRES_INFO_TRAMPOLINE + sizeof(fpres_info_head),
                   X4B(pnat_base, FPRES_INFO) + sizeof(fpres_info_head));
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        fpres_why = "protect";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    rel = (int32_t)((intptr_t)(pslot_page + FPRES_INFO_STUB) - (intptr_t)(X4B(pnat_base, FPRES_INFO) + 5));
    fpres_info_patched[0] = 0xe9;
    memcpy(fpres_info_patched + 1, &rel, 4);
    if (!pview_cas(FPRES_INFO, fpres_info_head, fpres_info_patched, 5)) {
        fpres_why = "info_entry";
        return 0;
    }
    fpres_info_installed = 1;
    return 1;
}
