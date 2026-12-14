/* Pilot teleport, part: the fail-safe: X4 took a slot player (stop 222), and the restore at an abnormal
 * stop. */

/* ---- X4 took a slot player ---- */

/* X4 took P_k: it gave it a camera, or (its body not ours in the tree) holds it in its parent's child
 * table. */
static const char *ptele_x4_took(unsigned k) {
    const pslot_slot *s = &pslots[k];
    unsigned char *camera = NULL;
    if (!s->seated || !s->player) {
        return NULL;
    }
    if (read_local(s->player + PFBODY_CAMERA, &camera, 8) && camera && camera != pfbody_no_camera) {
        return "slot_camera";
    }
    if (!(pfbody_mask >> (k - 1) & 1u) && pslot_listed(s->player)) {
        return "slot_connected";
    }
    return NULL;
}
/* pslot_leave's parent check failed for slot k (players/slots/pilot_slots.h pslot_moved_note). */
static void ptele_moved(unsigned k) {
    if (!ptele_armed || ptele_failed || k < 2 || k > PILOT_SLOTS) {
        return;
    }
    const char *why = ptele_x4_took(k);
    if (why) {
        ptele_failed_slot = k;
        (void)ptele_fail(why);
    }
}
/* pnat_pass, every tick, before the foot slots' pass. */
static int ptele_pass(uint64_t tick) {
    const uint64_t take = pilot_start - PILOT_SUPPRESS_LEAD;
    if (!ptele_armed) {
        return 1;
    }
    if (ptele_failed) {
        return 0;
    }
    if (tick == pilot_stop + 1) { /* before the seats' release: X4's handler for everybody from here */
        if (!ptele_install(0)) {
            return ptele_fail("teleport_entry_restore");
        }
        ptele_stage = "released";
        return 1;
    }
    if (tick < take || tick > pilot_stop) {
        return 1;
    }
    if (ptele_installed && *(void *volatile *)(X4P(PTELE_ENTRY)) != (void *)ptele_handler) {
        return ptele_fail("teleport_entry_lost");
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        const char *why = ptele_x4_took(k);
        if (why) {
            ptele_failed_slot = k;
            return ptele_fail(why);
        }
    }
    ptele_stage = "live";
    return 1;
}

/* ---- The restore at an abnormal stop ---- */

/* An abnormal stop (pnat_restore, after the bodies' restore, before the seats'): this client's cameras back
 * to its own player's, a P_k that X4 holds taken off with X4's own call. The frame thread outside every
 * scope only. */
static void ptele_restore(void) {
    if (!ptele_armed) {
        return;
    }
    if (!ptele_install(0)) {
        ptele_stage = "entry_left";
    }
    if (GetCurrentThreadId() != ui_thread || pstk_scope_slot || !pnat_base) {
        ptele_stage = "left";
        return;
    }
    unsigned char *universe = NULL, *own = NULL;
    if (!read_local(X4B(pnat_base, VPL_UNIVERSE), &universe, 8) || !universe) {
        return;
    }
    if (pslot_p1) {
        (void)read_local(pslot_p1 + PFBODY_CAMERA, &own, 8);
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        pslot_slot *s = &pslots[k];
        unsigned char *camera = NULL, *now[2] = {NULL, NULL};
        if (!s->seated || !s->player) {
            continue;
        }
        if (read_local(s->player + PFBODY_CAMERA, &camera, 8) && camera && camera != pfbody_no_camera &&
            own && own != camera && read_local(universe + PFBODY_CAMERAS, now, sizeof(now)) &&
            (now[0] == camera || now[1] == camera)) {
            if (now[0] == camera && ptele_set_camera) { /* X4's setter: +0x3c8 and the UI's notice */
                __try {
                    ptele_set_camera(own);
                } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                             : EXCEPTION_CONTINUE_SEARCH) {
                }
            }
            unsigned char *volatile *const cams = (unsigned char *volatile *)(universe + PFBODY_CAMERAS);
            if (cams[0] == camera) {
                cams[0] = own; /* the setter faulted or is not there */
            }
            if (cams[1] == camera) {
                cams[1] = own; /* +0x3d0, as 71a560 writes it (0x71a744) */
            }
            InterlockedIncrement64(&ptele_cameras_back);
        }
        if ((pfbody_mask >> (k - 1) & 1u) || !pslot_listed(s->player)) {
            continue;
        }
        if (!pfbody_connect || !pfbody_filter || !pslot_enter(k)) {
            InterlockedIncrement64(&ptele_kept);
            continue;
        }
        int fault = 0;
        const char *why = pfbody_call(s, NULL, &fault);
        unsigned char *parent = pfbody_parent(s);
        if (!fault && !parent) {
            /* the seat's pointer, for its release */
            *(unsigned char *volatile *)(s->player + 0x70) = pslot_at(s);
            InterlockedIncrement64(&ptele_taken_off);
        } else {
            InterlockedIncrement64(&ptele_kept);
        }
        (void)why;
        (void)pslot_leave(k);
    }
}
