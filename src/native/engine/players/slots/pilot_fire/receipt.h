/* Pilot fire, part: the PFIRE_1 receipt of the guns' state after the step, and the guns as text. */

/* ---- The receipt (slot 6) ---- */

/* Slot 6: the guns' native firing state after this tick's walk. */
static int hyb_slot_private(unsigned slot); /* determinism/attention/hybrid.h */
static uint64_t paim_receipt_take(void); /* players/input/pilot_aim.h: the aims since the last receipt */
/* With hybrid sectors (native_gate_hybrid) an owning slot's guns are reloaded as before but stay out of the
 * fold and the firing count: they are its sector's state. */
static int pfire_frame_text(char *out, size_t capacity) {
    uint64_t fold = 0;
    unsigned firing = 0;
    double now = 0;
    int timed = pfire_now(&now);
    if (!timed) {
        ++pfire_reload_skips;
    }
    for (unsigned i = 0; i < pilot_slot_count; i++) {
        pfire_slot *f = &pfire_slots[i];
        for (unsigned g = 0; f->leased && g < f->count; g++) {
            unsigned char active = 0;
            double last = 0;
            uint32_t magazine = 0;
            uint64_t bits = 0;
            if (pfire_find(f->guns[g].runtime) != f->guns[g].object) {
                continue; /* destroyed in this tick's walk */
            }
            if (timed) {
                ((pfire_reload_fn)(X4P(PFIRE_RELOAD)))(f->guns[g].object, now);
            }
            if (!read_local(f->guns[g].object + PFIRE_FIRING, &active, 1) ||
                !read_local(f->guns[g].object + PFIRE_LAST_SHOT, &last, 8) ||
                !read_local(f->guns[g].object + PFIRE_MAGAZINE, &magazine, 4)) {
                pfire_stage = "receipt";
                InterlockedIncrement64(&pfire_failures);
                return 0;
            }
            if (hyb_slot_private(i + 1)) {
                continue;
            }
            memcpy(&bits, &last, 8);
            firing += active != 0;
            fold += lockstep_seed(PFIRE_DOMAIN, stats.issued, pilot_slots[i].saved, g, bits,
                                  ((uint64_t)active << 32) | magazine);
        }
    }
    for (unsigned i = 0; (uirep_families & UIREP_FAMILY_MISSILES) && i < pilot_slot_count; i++) {
        if (!hyb_slot_private(i + 1)) {
            fold += lockstep_seed(
                    PFIRE_DOMAIN ^ 0x4dULL, stats.issued, pilot_slots[i].saved, pfire_missiles[i].shooting,
                    pfire_missiles[i].shooting ? pfire_missiles[i].target : 0, pfire_missiles[i].count);
        }
    }
    /* every leased gun's aims since the last receipt (pilot_aim.h): the gimbals were the first to part */
    fold += paim_receipt_take();
    pfire_receipt_tick = stats.issued;
    pfire_receipt = fold;
    pfire_frame_firing = firing;
    int n = snprintf(out, capacity, "PFIRE_1:%llu:%u:%016llx", (unsigned long long)stats.issued, firing,
                     (unsigned long long)fold);
    /* Missiles: per slot shooting.launchers after the fold; the target is in the fold (runtime IDs agree on
     * every client). */
    for (unsigned i = 0;
         n > 0 && (size_t)n < capacity && (uirep_families & UIREP_FAMILY_MISSILES) && i < pilot_slot_count;
         i++) {
        const pfire_missile_slot *m = &pfire_missiles[i];
        int more = hyb_slot_private(i + 1) ? snprintf(out + n, capacity - (size_t)n, "%sh", i ? "/" : ":M")
                                           : snprintf(out + n, capacity - (size_t)n, "%s%u.%u",
                                                      i ? "/" : ":M", m->shooting, m->count);
        if (more < 0) {
            return 0;
        }
        n += more;
    }
    return n > 0 && (size_t)n < capacity ? n : 0;
}

/* ---- The guns as the receipt reads them ---- */

/* The guns as the receipt reads them (slot:gun:active:last shot bits:magazine:controller class). */
static int pfire_guns_text(char *out, size_t capacity) {
    int n = 0;
    out[0] = 0;
    for (unsigned i = 0; i < pilot_slot_count; i++) {
        pfire_slot *f = &pfire_slots[i];
        for (unsigned g = 0; f->leased && g < f->count; g++) {
            unsigned char active = 0, *controller = NULL;
            uint64_t bits = 0;
            uint32_t magazine = 0;
            if (pfire_find(f->guns[g].runtime) != f->guns[g].object) {
                continue;
            }
            if (!read_local(f->guns[g].object + PFIRE_FIRING, &active, 1) ||
                !read_local(f->guns[g].object + PFIRE_LAST_SHOT, &bits, 8) ||
                !read_local(f->guns[g].object + PFIRE_MAGAZINE, &magazine, 4) ||
                !read_local(f->guns[g].object + PFIRE_CONTROLLER, &controller, 8)) {
                continue;
            }
            int more =
                    snprintf(out + n, capacity - (size_t)n, "%s%u:%u:%u:%016llx:%u:%s", n ? "," : "", i + 1,
                             g, active, (unsigned long long)bits, magazine, pfire_class(controller));
            if (more < 0 || (size_t)(n + more) >= capacity) {
                return n;
            }
            n += more;
        }
    }
    return n;
}
