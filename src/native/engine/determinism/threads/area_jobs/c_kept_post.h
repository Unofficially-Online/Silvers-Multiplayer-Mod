/* Area jobs, kept C part: the area body's post site through our own page (the page written by VirtualProtect,
 * pview_abs_jump and FlushInstructionCache, the call by pview_cas): C in both builds until the core offers
 * an own code page (CORE-REQUESTS.md, R14's CodePage::write_executable); the Rust calls it by import. */

/* The body's post site through our page (a call: rcx, rdx, xmm2 as X4 passes them). */
static int areaj_post_install(void) {
    if (areaj_post_installed) {
        return 1;
    }
    if (!pnat_base) {
        areaj_defer_why = "no_image";
        return 0;
    }
    int32_t rel = (int32_t)((intptr_t)(X4B(pnat_base, AREAJ_POST)) -
                            (intptr_t)(X4B(pnat_base, AREAJ_POST_SITE) + 5));
    unsigned char original[5] = {0xe8, 0, 0, 0, 0};
    memcpy(original + 1, &rel, 4);
    if (memcmp(X4B(pnat_base, AREAJ_POST_SITE), original, 5)) {
        areaj_defer_why = "post_site";
        return 0;
    }
    if (!areaj_page && !(areaj_page = pslot_alloc_page())) {
        areaj_defer_why = "page";
        return 0;
    }
    const intptr_t d = (intptr_t)areaj_page - (intptr_t)(X4B(pnat_base, AREAJ_POST_SITE) + 5);
    if (d <= INT32_MIN || d >= INT32_MAX) {
        areaj_defer_why = "page_far";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(areaj_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        areaj_defer_why = "page_protect";
        return 0;
    }
    memset(areaj_page, 0xcc, 0x20);
    pview_abs_jump(areaj_page, (void *)areaj_post);
    if (!VirtualProtect(areaj_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        areaj_defer_why = "page_protect";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), areaj_page, PVIEW_PAGE);
    rel = (int32_t)d;
    areaj_post_patched[0] = 0xe8;
    memcpy(areaj_post_patched + 1, &rel, 4);
    if (!pview_cas(AREAJ_POST_SITE, original, areaj_post_patched, 5)) {
        areaj_defer_why = "post_write";
        return 0;
    }
    areaj_post_installed = 1;
    return 1;
}
static void areaj_post_uninstall(void) {
    if (!areaj_post_installed) {
        return;
    }
    int32_t rel = (int32_t)((intptr_t)(X4B(pnat_base, AREAJ_POST)) -
                            (intptr_t)(X4B(pnat_base, AREAJ_POST_SITE) + 5));
    unsigned char original[5] = {0xe8, 0, 0, 0, 0};
    memcpy(original + 1, &rel, 4);
    if (pview_cas(AREAJ_POST_SITE, areaj_post_patched, original, 5)) {
        areaj_post_installed = 0;
    }
}
