/* Patch only the refresh call. Leave the view events stub (0xfc0) in place. */
static void pflock_install(int on) {
    if (on && !pflock_installed) {
        pflock_native = (pflock_refresh_fn)(void *)(X4P(PFLOCK_REFRESH));
        pflock_truth_of = pflock_truth;
        pflock_updates = pflock_changed = pflock_faults = 0;
        if (((PFLOCK_SITE + 4u) & ~15u) != (PFLOCK_SITE & ~15u) ||
            !pres_site_install(PFLOCK_SITE, PFLOCK_REFRESH, PFLOCK_STUB, (void *)pflock_refresh,
                               pflock_patched)) {
            return;
        }
        pflock_installed = 1;
    } else if (!on && pflock_installed) {
        if (pres_site_uninstall(PFLOCK_SITE, PFLOCK_REFRESH, pflock_patched)) {
            pflock_installed = 0;
        }
    }
}
