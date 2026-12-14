/* Mass traffic, part: install and removal of the two shared calls and of the quit site, by CAS. */

static int mt_install_patches(void) {
    for (unsigned i = 0; i < MT_SITES; i++) {
        if (!mt_cas_disp(mt_sites[i].rva, mt_disp_to(mt_sites[i].rva, X4P(mt_sites[i].iat)),
                         mt_disp_to(mt_sites[i].rva, mt_page + 8 * i))) {
            return 0;
        }
        mt_site_done[i] = 1;
    }
    return 1;
}
/* Restore every site still holding our displacement; 1 when none is left patched. */
static int mt_remove_patches(void) {
    int all = 1;
    for (unsigned i = 0; i < MT_SITES; i++) {
        if (mt_site_done[i]) {
            int state = mt_site_state(i);
            if (state == 1 && mt_cas_disp(mt_sites[i].rva, mt_disp_to(mt_sites[i].rva, mt_page + 8 * i),
                                          mt_disp_to(mt_sites[i].rva, X4P(mt_sites[i].iat)))) {
                mt_site_done[i] = 0;
            } else if (state == 0) {
                mt_site_done[i] = 0;
            } else {
                all = 0;
            }
        }
    }
    return all;
}
/* The quit site, after the shared sites (their page); 0 leaves it X4's. */
static int mt_quit_install(void) {
    if (mt_quit_done) {
        return 1;
    }
    if (!mt_page || !mt_disp_fits(MT_QUIT_SITE, mt_page + 8 * MT_SITES) || mt_quit_state() != 0) {
        return 0;
    }
    void *entry = (void *)mt_quit_wait;
    memcpy(mt_page + 8 * MT_SITES, &entry, sizeof(entry));
    if (!mt_cas_disp(MT_QUIT_SITE, mt_disp_to(MT_QUIT_SITE, X4P(MT_WAIT_IAT)),
                     mt_disp_to(MT_QUIT_SITE, mt_page + 8 * MT_SITES))) {
        return 0;
    }
    mt_quit_done = 1;
    return 1;
}
/* Back to X4's call by CAS (a foreign value stays). A wait in progress keeps its duty. */
static void mt_quit_remove(void) {
    if (!mt_quit_done) {
        return;
    }
    const int state = mt_quit_state();
    if (state == 0 ||
        (state == 1 && mt_cas_disp(MT_QUIT_SITE, mt_disp_to(MT_QUIT_SITE, mt_page + 8 * MT_SITES),
                                   mt_disp_to(MT_QUIT_SITE, X4P(MT_WAIT_IAT))))) {
        mt_quit_done = 0;
    }
}
