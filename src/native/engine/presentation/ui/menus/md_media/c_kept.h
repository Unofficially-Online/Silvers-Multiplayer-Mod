/* MD media, kept C part: the near page's stubs and trampolines of the UI's four entries, the two sites,
 * their restore. C in both builds until the core offers near-page code (RESHAPE CORE-REQUESTS.md,
 * lane ui-b). */

/* One of the UI's four entries: its first six bytes run from the trampoline, the entry jumps to the
 * function here. */
static int mdv_ui_install(unsigned i) {
    static const mdv_lua_fn hooks[MDV_UI] = {mdv_lua_priority, mdv_lua_start, mdv_lua_stop, mdv_lua_release};
    DWORD old, ignored;
    unsigned char *const stub = pslot_page + mdv_ui[i].stub, *const trampoline =
                                                                     pslot_page + mdv_ui[i].trampoline;
    if (memcmp(X4B(pnat_base, mdv_ui[i].rva), mdv_ui[i].head, 6) ||
        !VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return 0;
    }
    pview_abs_jump(stub, (void *)hooks[i]);
    memcpy(trampoline, mdv_ui[i].head, 6);
    pview_abs_jump(trampoline + 6, X4B(pnat_base, mdv_ui[i].rva) + 6);
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    const int32_t rel = (int32_t)((intptr_t)stub - (intptr_t)(X4B(pnat_base, mdv_ui[i].rva) + 5));
    mdv_ui_patched[i][0] = 0xe9;
    memcpy(mdv_ui_patched[i] + 1, &rel, 4);
    mdv_ui_patched[i][5] = 0x90;
    mdv_ui_original[i] = (mdv_lua_fn)(void *)trampoline;
    if (!pview_cas(mdv_ui[i].rva, mdv_ui[i].head, mdv_ui_patched[i], 6)) {
        return 0;
    }
    mdv_ui_installed[i] = 1;
    return 1;
}
/* Everything of ours back that still holds what we wrote; 1 when nothing is left. */
static int mdv_uninstall(void) {
    for (unsigned i = 0; i < MDV_UI; i++) {
        if (mdv_ui_installed[i] && pview_cas(mdv_ui[i].rva, mdv_ui_patched[i], mdv_ui[i].head, 6)) {
            mdv_ui_installed[i] = 0;
        }
    }
    if (mdv_slot_installed && mdv_slot_swap((void *)mdv_action, (void *)mdv_fn.action)) {
        mdv_slot_installed = 0;
    }
    if (mdv_site_installed && pres_site_uninstall(MDV_MAKE_SITE, MDV_MAKE, mdv_site_patched)) {
        mdv_site_installed = 0;
    }
    if (mdv_conv_installed && pres_site_uninstall(MDV_CONV_SITE, MDV_ADD, mdv_conv_patched)) {
        mdv_conv_installed = 0;
    }
    int left = mdv_slot_installed || mdv_site_installed || mdv_conv_installed;
    for (unsigned i = 0; i < MDV_UI; i++) {
        left |= mdv_ui_installed[i];
    }
    return !left;
}
/* In the probe's frame: the frame thread, outside MD and the UI's functions, so nothing is inside what
 * changes. All of it or nothing: without the UI's four answers, every UI would start the picture over. */
static void mdv_install(void) {
    if (mdv_install_tried || !pslot_page) {
        return;
    }
    mdv_install_tried = 1;
    for (unsigned i = 0; i < MDV_UI; i++) {
        if (!mdv_ui_install(i)) {
            mdv_uninstall();
            mdv_why = mdv_ui[i].name;
            return;
        }
    }
    if (!pres_site_install(MDV_MAKE_SITE, MDV_MAKE, MDV_MAKE_STUB, (void *)mdv_make, mdv_site_patched)) {
        mdv_uninstall();
        mdv_why = "site";
        return;
    }
    mdv_site_installed = 1;
    if (!mdv_slot_swap((void *)mdv_fn.action, (void *)mdv_action)) {
        mdv_uninstall();
        mdv_why = "slot";
        return;
    }
    mdv_slot_installed = 1;
    /* the conversation's picture (header, talk): with Move pinned; without it the UI's, as before */
    if (mdv_conv_pinned &&
        pres_site_install(MDV_CONV_SITE, MDV_ADD, MDV_CONV_STUB, (void *)mdv_conv_add, mdv_conv_patched)) {
        mdv_conv_installed = 1;
    }
}
