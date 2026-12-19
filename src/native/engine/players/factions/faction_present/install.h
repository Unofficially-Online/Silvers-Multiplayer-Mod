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
/* The entry jump at `rva` to `to` (a stub on a near page) as its 5 bytes (`jmp rel32`) in `patched`. */
static void fpres_jump_to(unsigned char *patched, const unsigned char *to, unsigned rva) {
    const int32_t rel = (int32_t)((intptr_t)to - (intptr_t)(X4B(pnat_base, rva) + 5));
    patched[0] = 0xe9;
    memcpy(patched + 1, &rel, 4);
}
/* The entry jump at `rva` to the slots' near page's `stub` (fpres_jump_to). */
static void fpres_jump_patch(unsigned char *patched, unsigned stub, unsigned rva) {
    fpres_jump_to(patched, pslot_page + stub, rva);
}
/* The entry of "known to" through the near page's stub; its first two instructions on a trampoline, the
 * short jump of the second as a near one to the same place. */
static int fpres_known_install(void) {
    DWORD old, ignored;
    int32_t rel = 0;
    if (fpres_entries.known_on) {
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
    fpres_jump_patch(fpres_entries.known, FPRES_KNOWN_STUB, FPRES_KNOWN);
    if (!pview_cas(FPRES_KNOWN, fpres_known_head, fpres_entries.known, 5)) {
        fpres_why = "known_entry";
        return 0;
    }
    fpres_entries.known_on = 1;
    return 1;
}
/* The entry of the character lookup through the near page's stub, its first instruction on a trampoline. */
static int fpres_cast_install(void) {
    DWORD old, ignored;
    if (fpres_entries.cast_on) {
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
    fpres_jump_patch(fpres_entries.cast, FPRES_CAST_STUB, FPRES_CAST);
    if (!pview_cas(FPRES_CAST, fpres_cast_head, fpres_entries.cast, 5)) {
        fpres_why = "cast_entry";
        return 0;
    }
    fpres_entries.cast_on = 1;
    return 1;
}
/* The entry of the info test through the near page's stub, its first two instructions on a trampoline. */
static int fpres_info_install(void) {
    DWORD old, ignored;
    if (fpres_entries.info_on) {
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
    fpres_jump_patch(fpres_entries.info, FPRES_INFO_STUB, FPRES_INFO);
    if (!pview_cas(FPRES_INFO, fpres_info_head, fpres_entries.info, 5)) {
        fpres_why = "info_entry";
        return 0;
    }
    fpres_entries.info_on = 1;
    return 1;
}
/* The UI player faction's tail jump through the near page's stub to fpres_ui_owner (its other bytes stay). */
static int fpres_ui_owner_install(void) {
    DWORD old, ignored;
    const x4_function pin = x4_pin_ui_player_faction_of_player_entity;
    const unsigned site = X4_RVA_UI_PLAYER_FACTION_OF_PLAYER_ENTITY_OWNER_JUMP;
    const unsigned char *const head = x4_ui_player_faction_of_player_entity_owner_jump_original;
    if (fpres_entries.ui_owner_on) {
        return 1;
    }
    if (!pslot_page && !(pslot_page = pslot_alloc_page())) {
        fpres_why = "page";
        return 0;
    }
    if (!hash_ok(X4B(pnat_base, pin.rva), pin.size, pin.sha900) || memcmp(X4B(pnat_base, site), head, 5)) {
        fpres_why = "ui_owner_pin";
        return 0;
    }
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        fpres_why = "protect";
        return 0;
    }
    pview_abs_jump(pslot_page + FPRES_UI_OWNER_STUB, (const unsigned char *)fpres_ui_owner);
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        fpres_why = "protect";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    fpres_jump_patch(fpres_entries.ui_owner, FPRES_UI_OWNER_STUB, site);
    if (!pview_cas(site, head, fpres_entries.ui_owner, 5)) {
        fpres_why = "ui_owner_entry";
        return 0;
    }
    fpres_entries.ui_owner_on = 1;
    return 1;
}
/* The UI hostility test's entry through the near page's stub to fpres_hostile, its first instruction on a
 * trampoline. */
static int fpres_hostile_install(void) {
    DWORD old, ignored;
    const x4_function pin = x4_pin_ui_player_hostile_to_player;
    const unsigned entry = X4_RVA_UI_PLAYER_HOSTILE_TO_PLAYER_ENTRY;
    const unsigned char *const head = x4_ui_player_hostile_to_player_entry_original;
    if (fpres_entries.hostile_on) {
        return 1;
    }
    if (!pslot_page && !(pslot_page = pslot_alloc_page())) {
        fpres_why = "page";
        return 0;
    }
    if (!hash_ok(X4B(pnat_base, pin.rva), pin.size, pin.sha900) || memcmp(X4B(pnat_base, entry), head, 5)) {
        fpres_why = "hostile_pin";
        return 0;
    }
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        fpres_why = "protect";
        return 0;
    }
    pview_abs_jump(pslot_page + FPRES_HOSTILE_STUB, (const unsigned char *)fpres_hostile);
    memcpy(pslot_page + FPRES_HOSTILE_TRAMPOLINE, head, 5);
    pview_abs_jump(pslot_page + FPRES_HOSTILE_TRAMPOLINE + 5u, X4B(pnat_base, entry) + 5u);
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        fpres_why = "protect";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    fpres_jump_patch(fpres_entries.hostile, FPRES_HOSTILE_STUB, entry);
    if (!pview_cas(entry, head, fpres_entries.hostile, 5)) {
        fpres_why = "hostile_entry";
        return 0;
    }
    fpres_entries.hostile_on = 1;
    return 1;
}
/* The relation answer's entry (GetRelationStatus3) through faction present's own page's stub to fpres_target,
 * its first instructions on a trampoline there (the slots' near page has no room left). */
static int fpres_target_install(void) {
    DWORD old, ignored;
    const x4_function pin = x4_pin_ui_player_relation_of_component;
    const unsigned entry = X4_RVA_UI_PLAYER_RELATION_OF_COMPONENT_ENTRY;
    const unsigned char *const head = x4_ui_player_relation_of_component_entry_original;
    if (fpres_entries.target_on) {
        return 1;
    }
    if (!fpres_page && !(fpres_page = pslot_alloc_page())) {
        fpres_why = "page";
        return 0;
    }
    if (!hash_ok(X4B(pnat_base, pin.rva), pin.size, pin.sha900) ||
        memcmp(X4B(pnat_base, entry), head, FPRES_TARGET_HEAD)) {
        fpres_why = "target_pin";
        return 0;
    }
    if (!VirtualProtect(fpres_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        fpres_why = "protect";
        return 0;
    }
    pview_abs_jump(fpres_page + FPRES_TARGET_STUB, (const unsigned char *)fpres_target);
    memcpy(fpres_page + FPRES_TARGET_TRAMPOLINE, head, FPRES_TARGET_HEAD);
    pview_abs_jump(fpres_page + FPRES_TARGET_TRAMPOLINE + FPRES_TARGET_HEAD,
                   X4B(pnat_base, entry) + FPRES_TARGET_HEAD);
    if (!VirtualProtect(fpres_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        fpres_why = "protect";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), fpres_page, PVIEW_PAGE);
    fpres_jump_to(fpres_entries.target, fpres_page + FPRES_TARGET_STUB, entry);
    if (!pview_cas(entry, head, fpres_entries.target, 5)) {
        fpres_why = "target_entry";
        return 0;
    }
    fpres_entries.target_on = 1;
    return 1;
}
