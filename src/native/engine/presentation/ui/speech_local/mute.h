/* Speech local, part: the mute answer. The step's answer from where this client's player is, on the
 * speak timer's mute site, and the answer of an owned MD frame for its length. */

/* ---- The mute answer ---- */

/* The class-0x58 (sector) ancestor of a component, itself included; NULL when none. */
static void *spl_sector_of(void *object) {
    unsigned char *p = object;
    for (unsigned depth = 0; p && depth < 24; depth++) {
        void **vtable = NULL;
        if (!read_local(p, &vtable, 8) || !vtable) {
            return NULL;
        }
        int (*is_a)(void *, int) = NULL;
        if (!read_local((unsigned char *)vtable + 0x11e8, &is_a, 8) || !is_a) {
            return NULL;
        }
        if (is_a(p, 0x58)) {
            return p;
        }
        if (!read_local(p + 0x70, &p, 8)) {
            return NULL;
        }
    }
    return NULL;
}
/* 1 mute, 0 play, -1 unknown (keep). */
static int spl_want(void) {
    if (spl_catching_up()) {
        ++spl_catchup;
        return 1;
    }
    const unsigned slot = stats.slot;
    if (slot < 2 || slot > PILOT_SLOTS) {
        return 0;
    }
    const pslot_slot *s = &pslots[slot];
    if (!s->seated || s->walking || !s->ship || !pslot_p1) {
        ++spl_unknown;
        return -1;
    }
    void *mine = spl_sector_of(s->ship), *theirs = spl_sector_of(pslot_p1);
    if (!mine || !theirs) {
        ++spl_unknown;
        return -1;
    }
    if (mine != theirs) {
        ++spl_far;
        return 1;
    }
    ++spl_near;
    return 0;
}
/* The site to this answer (the CAS); a value that is neither is the speak timer's failure. */
static int spl_site(int mute) {
    if (mute == spl_site_muted) {
        return 1;
    }
    if (!speak_site_swap(SPEAK_MUTE_SITE, mute ? SPEAK_MUTE_ORIGINAL : SPEAK_MUTE_PATCHED,
                         mute ? SPEAK_MUTE_PATCHED : SPEAK_MUTE_ORIGINAL)) {
        spl_stage = "cas";
        speak_timer_stage = "mute_site";
        InterlockedIncrement64(&speak_timer_failures);
        return 0;
    }
    spl_site_muted = mute;
    ++spl_toggles;
    return 1;
}
/* The answer; without the lazy site the site with it at once. */
static int spl_set(int mute) {
    if (mute == spl_muted) {
        return 1;
    }
    if (!spl_lazy && !spl_site(mute)) {
        return 0;
    }
    spl_muted = mute;
    ++spl_flips;
    return 1;
}
/* An MD frame of a cue slot k owns starts (the frame rule, on the simulation's thread): the lines it starts
 * are slot k's. */
static void spl_owner_enter(unsigned k) {
    if (!spl_armed || !stats.active || k < 1 || k > PILOT_SLOTS) {
        return;
    }
    if (spl_owner_depth++) {
        return; /* a frame inside a frame of the same scope: the outermost decides */
    }
    spl_owner_before = spl_muted;
    ++spl_owner_frames;
    const int mute = spl_catching_up() || stats.slot != k;
    if (mute) {
        ++spl_owner_muted;
    } else {
        ++spl_owner_played;
    }
    (void)spl_set(mute);
}
/* ...and ends: the step's answer is back. */
static void spl_owner_leave(void) {
    if (!spl_owner_depth || --spl_owner_depth) {
        return;
    }
    if (spl_armed) {
        (void)spl_set(spl_owner_before);
        if (spl_lazy) {
            (void)spl_site(spl_muted);
        }
    } /* lazy: only after a line started in it */
}
