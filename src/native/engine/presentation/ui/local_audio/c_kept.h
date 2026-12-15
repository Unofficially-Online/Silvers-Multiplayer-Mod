/* The C installer owns the near page and the five checked sites for both implementations.
 * The restore path undoes every successful write on a partial install. */
/* gate.local_audio(1): before the first tick, on the frame thread. */
static int laud_arm(void) {
    DWORD old, ignored;
    if (laud_installed) {
        laud_on = 1;
        return 1;
    }
    if (stats.issued || !pnat_base || !image) {
        laud_why = stats.issued ? "late" : "no_image";
        return 0;
    }
    if (!laud_pins()) {
        laud_why = "pins";
        return 0;
    }
    if (!laud_page && !(laud_page = pslot_alloc_page())) {
        laud_why = "page";
        return 0;
    }
    if (!VirtualProtect(laud_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        laud_why = "protect";
        return 0;
    }
    memset(laud_page, 0xcc, LAUD_PAGE_USED);
    pview_abs_jump(laud_page + LAUD_PAGE_MUSIC, (void *)laud_music_entry);
    memcpy(laud_page + LAUD_PAGE_MUSIC_TRAMP, laud_music_head, 5);
    pview_abs_jump(laud_page + LAUD_PAGE_MUSIC_TRAMP + 5, X4B(pnat_base, LAUD_MUSIC) + 5);
    pview_abs_jump(laud_page + LAUD_PAGE_SOUND, (void *)laud_collect_sound);
    pview_abs_jump(laud_page + LAUD_PAGE_TAKE, (void *)laud_collect_take);
    laud_alert_page();
    if (!VirtualProtect(laud_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        laud_why = "protect";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), laud_page, PVIEW_PAGE);
    const intptr_t dm = (intptr_t)(laud_page + LAUD_PAGE_MUSIC) - (intptr_t)(X4B(pnat_base, LAUD_MUSIC) + 5);
    const intptr_t ds =
            (intptr_t)(laud_page + LAUD_PAGE_SOUND) - (intptr_t)(X4B(pnat_base, LAUD_COLLECT_SOUND) + 5);
    const intptr_t dt =
            (intptr_t)(laud_page + LAUD_PAGE_TAKE) - (intptr_t)(X4B(pnat_base, LAUD_COLLECT_TAKE) + 5);
    const intptr_t da =
            (intptr_t)(laud_page + LAUD_PAGE_ALERT) - (intptr_t)(X4B(pnat_base, LAUD_ALERT_SOUND) + 5);
    const intptr_t dk =
            (intptr_t)(laud_page + LAUD_PAGE_ATTACK) - (intptr_t)(X4B(pnat_base, LAUD_ATTACK_SITE) + 5);
    if (dm < INT32_MIN || dm > INT32_MAX || ds < INT32_MIN || ds > INT32_MAX || dt < INT32_MIN ||
        dt > INT32_MAX || da < INT32_MIN || da > INT32_MAX || dk < INT32_MIN || dk > INT32_MAX) {
        laud_why = "page";
        return 0;
    }
    int32_t rel = (int32_t)dm;
    laud_music_patched[0] = 0xe9;
    memcpy(laud_music_patched + 1, &rel, 4);
    memcpy(laud_sound_original, X4B(pnat_base, LAUD_COLLECT_SOUND), 5);
    rel = (int32_t)ds;
    laud_sound_patched[0] = 0xe8;
    memcpy(laud_sound_patched + 1, &rel, 4);
    rel = (int32_t)dt;
    laud_take_patched[0] = 0xe8;
    memcpy(laud_take_patched + 1, &rel, 4);
    laud_take_patched[5] = 0x90;
    laud_alert_bytes((int32_t)da, (int32_t)dk);
    laud_reset();
    laud_on = 1;   /* the first arming: counters from 0 */
    if (!pview_cas(LAUD_MUSIC, laud_music_head, laud_music_patched, 5)) {
        laud_on = 0;
        laud_why = "music_entry";
        return 0;
    }
    laud_installed = 1;   /* the restore below puts back what is ours */
    if (!pview_cas(LAUD_COLLECT_SOUND, laud_sound_original, laud_sound_patched, 5) ||
        !pview_cas(LAUD_COLLECT_TAKE, laud_take_call, laud_take_patched, 6)) {
        laud_restore();
        laud_why = "collect_site";
        return 0;
    }
    if (!pview_cas(LAUD_ALERT_SOUND, laud_alert_original, laud_alert_patched, 5) ||
        !pview_cas(LAUD_ATTACK_SITE, laud_attack_original, laud_attack_patched, 5)) {
        laud_restore();
        laud_why = "alert_site";
        return 0;
    }
    laud_why = "-";
    return 1;
}
