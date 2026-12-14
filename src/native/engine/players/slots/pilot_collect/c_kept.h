/* players/slots/pilot_collect, kept C part: the pins, the page of the sound calls' jumps, the code and vtable
 * writes (CORE-REQUESTS.md "pilot_collect"). */

/* ---- Pins, install, restore ---- */

static int pkup_call_is(unsigned site, unsigned target) {
    const unsigned char *call = X4B(pnat_base, site);
    int32_t rel;
    memcpy(&rel, call + 1, 4);
    return call[0] == 0xe8 && rel == X4D(target, site + 5u) && ((site + 4u) & ~15u) == (site & ~15u);
}
static int pkup_pins(void) {
    if (!hash_ok(X4B(pnat_base, PKUP_OCCUPIED), PKUP_OCCUPIED_SIZE, PKUP_OCCUPIED_SHA)) {
        pin_failed_rva = PKUP_OCCUPIED;
        return 0;
    }
    if (!hash_ok(X4B(pnat_base, PKUP_SHIP_DATA), PKUP_SHIP_DATA_SIZE, PKUP_SHIP_DATA_SHA)) {
        pin_failed_rva = PKUP_SHIP_DATA;
        return 0;
    }
    for (unsigned i = 0; i < PKUP_KINDS; i++) {
        const pkup_kind *c = &pkup_kinds[i];
        if (!hash_ok(X4B(pnat_base, c->pin), c->pin_size, c->pin_sha) ||
            (c->sound && !pkup_call_is(c->sound, PKUP_SOUND))) {
            pin_failed_rva = c->pin;
            return 0;
        }
        for (unsigned e = 0; e < PKUP_ENTRIES && c->entries[e]; e++) {
            void *now = NULL;
            if (!read_local(X4B(pnat_base, c->entries[e]), &now, 8) ||
                now != (void *)(X4B(pnat_base, c->target))) {
                pin_failed_rva = c->entries[e];
                return 0;
            }
        }
    }
    pkup_fn.occupied = (void **(*)(void *, void **))(void *)(X4B(pnat_base, PKUP_OCCUPIED));
    pkup_fn.ship_data = (const unsigned char *(*)(const void *))(void *)(X4B(pnat_base, PKUP_SHIP_DATA));
    pkup_fn.sound = (pkup_sound_fn)(void *)(X4B(pnat_base, PKUP_SOUND));
    return 1;
}
static void pkup_restore(void);
/* With the pilot death module's notices (its first pass, frame thread). */
static void pkup_install(void) {
    DWORD old, ignored;
    if (pkup_installed) {
        return;
    }
    if (!pnat_base) {
        pkup_why = "no_image";
        return;
    }
    if (!pkup_pins()) {
        pkup_why = "pins";
        return;
    }
    if (!pkup_page && !(pkup_page = pslot_alloc_page())) {
        pkup_why = "page";
        return;
    }
    if (!VirtualProtect(pkup_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        pkup_why = "protect";
        return;
    }
    memset(pkup_page, 0xcc, 0x100);
    for (unsigned i = 0; i < PKUP_KINDS; i++) {
        pview_abs_jump(pkup_page + 0x20u * i, (void *)pkup_sound);
    }
    if (!VirtualProtect(pkup_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        pkup_why = "protect";
        return;
    }
    FlushInstructionCache(GetCurrentProcess(), pkup_page, PVIEW_PAGE);
    pkup_on = 1;
    pkup_installed = 1; /* the restore below puts back what is ours */
    for (unsigned i = 0; i < PKUP_KINDS; i++) {
        const pkup_kind *c = &pkup_kinds[i];
        if (c->sound) {
            const intptr_t d = (intptr_t)(pkup_page + 0x20u * i) - (intptr_t)(X4B(pnat_base, c->sound) + 5);
            unsigned char original[5];
            memcpy(original, X4B(pnat_base, c->sound), 5);
            if (d < INT32_MIN || d > INT32_MAX) {
                pkup_restore();
                pkup_why = "page";
                return;
            }
            int32_t rel = (int32_t)d;
            pkup_sound_patched[i][0] = 0xe8;
            memcpy(pkup_sound_patched[i] + 1, &rel, 4);
            if (!pview_cas(c->sound, original, pkup_sound_patched[i], 5)) {
                memset(pkup_sound_patched[i], 0, 5);
                pkup_restore();
                pkup_why = "sound";
                return;
            }
        }
        for (unsigned e = 0; e < PKUP_ENTRIES && c->entries[e]; e++) {
            if (!script_rng_slot_swap(c->entries[e], X4B(pnat_base, c->target), pkup_touches[i])) {
                pkup_restore();
                pkup_why = "vtable";
                return;
            }
            pkup_swapped[i][e] = 1;
        }
    }
    pkup_why = "-";
}
static void pkup_restore(void) {
    int clean = 1;
    if (!pkup_installed) {
        return;
    }
    for (unsigned i = 0; i < PKUP_KINDS; i++) {
        const pkup_kind *c = &pkup_kinds[i];
        for (unsigned e = 0; e < PKUP_ENTRIES && c->entries[e]; e++) {
            if (!pkup_swapped[i][e]) {
                continue;
            }
            if (script_rng_slot_swap(c->entries[e], pkup_touches[i], X4B(pnat_base, c->target))) {
                pkup_swapped[i][e] = 0;
            } else {
                clean = 0;
            }
        }
        if (pkup_sound_patched[i][0] == 0xe8) {
            const intptr_t d =
                    (intptr_t)(X4B(pnat_base, PKUP_SOUND)) - (intptr_t)(X4B(pnat_base, c->sound) + 5);
            unsigned char original[5] = {0xe8, 0, 0, 0, 0};
            int32_t rel = (int32_t)d;
            memcpy(original + 1, &rel, 4);
            if (pview_cas(c->sound, pkup_sound_patched[i], original, 5)) {
                memset(pkup_sound_patched[i], 0, 5);
            } else {
                clean = 0;
            }
        }
    }
    pkup_on = 0;
    if (clean) {
        pkup_installed = 0;
    } else {
        pkup_why = "restore";
    }
}
