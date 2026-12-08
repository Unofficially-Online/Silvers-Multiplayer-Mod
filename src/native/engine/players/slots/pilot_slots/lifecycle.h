/* Pilot slots, part: the seats' end, the caller table, the checks of every pass, the pass and the replay,
 * arming and the stop. */

/* ---- Release ---- */
static int pslot_release(unsigned k) {
    if (k >= 2 && k <= PILOT_SLOTS) {
        pslot_post_drop(k, &pslots[k]); /* a held pilot post entry goes back with the seat */
    }
    pslot_slot *s = &pslots[k];
    if (!s->seated) {
        return 1;
    }
    /* On foot (pilot_foot_slots): its controller went at the stand-up; only the seat's pointers go back. */
    if (s->walking || s->docked) {
        pslot_unseat_player(s);
        s->seated = 0;
        s->released = 1;
        s->walking = 0;
        s->docked = 0;
        s->at_post = 0;
        s->aboard = NULL;
        return 1;
    } /* docked: X4 took it at the dock */
    void **vtable = NULL, *release = NULL;
    int fault = 0;
    if (!read_local(s->ship, &vtable, 8) || !vtable || !read_local(vtable + PSLOT_RELEASE, &release, 8) ||
        release != (void *)pslot_fn.release) {
        return pslot_fail("release_vtable");
    }
    if (!pslot_enter(k)) {
        return pslot_fail("release_scope");
    }
    int restored =
            InterlockedCompareExchangePointer((void *volatile *)s->controller, X4B(pnat_base, PSLOT_VTABLE),
                                              &s->vt.slots[0]) == (void *)&s->vt.slots[0];
    if (restored) {
        ++pslot_own_release;
        __try {
            ((void (*)(void *))release)(s->ship);
        } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                     : EXCEPTION_CONTINUE_SEARCH) {
            fault = 1;
        }
        --pslot_own_release;
        s->controller = NULL;
    }
    int left = pslot_leave(k);
    if (!restored) {
        return pslot_fail("release_vtable_lost");
    }
    pslot_unseat_player(s);
    s->seated = 0;
    s->released = 1;
    if (fault) {
        return pslot_fail("release_fault");
    }
    return left ? 1 : pslot_fail("release_leave");
}
/* The ship is already being killed: the controller stays with it, under this vtable copy, until X4
 * deletes it. Readers get the last answers; what would run in a scope does nothing. */
static void pslot_retire(unsigned k) {
    if (k >= 2 && k <= PILOT_SLOTS) {
        pslot_post_drop(k, &pslots[k]); /* a held pilot post entry goes back with the seat */
    }
    pslot_slot *s = &pslots[k];
    s->retired[s->retired_next++ % PSLOT_RETIRED] = s->controller;
    s->controller = NULL;
    s->seated = 0;
    s->released = 1;
    s->docked = 0;
    s->at_post = 0;
    s->aboard = NULL;
    pslot_unseat_player(s);
    s->room = NULL;
}
static int pslot_release_all(void) {
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (!pslot_release(k)) {
            return 0;
        }
    }
    if (!pslot_hook_uninstall()) {
        return pslot_fail("hook_restore");
    }
    pslot_stage = "released";
    return 1;
}

/* ---- Callers outside the scope ---- */

/* The caller ring into the table (frame thread, every pass); out of order is fine for counts. */
static void pslot_callers_drain(void) {
    unsigned head = (unsigned)InterlockedCompareExchange(&pslot_caller_head, 0, 0);
    if (head - pslot_caller_tail > PSLOT_CALLER_RING) {
        pslot_caller_dropped += head - pslot_caller_tail - PSLOT_CALLER_RING;
        pslot_caller_tail = head - PSLOT_CALLER_RING;
    }
    for (; pslot_caller_tail != head; pslot_caller_tail++) {
        unsigned at = pslot_caller_tail & (PSLOT_CALLER_RING - 1u),
                 slot = (unsigned)pslot_caller_ring[at].slot;
        uintptr_t address = (uintptr_t)pslot_caller_ring[at].address, base = (uintptr_t)pnat_base;
        unsigned rva = address >= base && X4RB(base, address) < VPL_IMAGE_SPAN
                               ? (unsigned)(X4RB(base, address))
                               : 0xffffffffu,
                 i = 0;
        for (; i < pslot_callers; i++) {
            if (pslot_caller_table[i].slot == slot && pslot_caller_table[i].rva == rva) {
                break;
            }
        }
        if (i == pslot_callers) {
            if (pslot_callers == PSLOT_CALLER_TABLE) {
                ++pslot_caller_dropped;
                continue;
            }
            pslot_caller_table[i].slot = slot;
            pslot_caller_table[i].rva = rva;
            pslot_caller_table[i].count = 0;
            ++pslot_callers;
        }
        ++pslot_caller_table[i].count;
    }
}
/* slot:caller rva:count of the stock entries called outside the scope while simulating. */
static int pslot_callers_text(char *out, size_t capacity) {
    int n = snprintf(out, capacity, "callers=%u dropped=%llu", pslot_callers,
                     (unsigned long long)pslot_caller_dropped);
    for (unsigned s = 0; n > 0 && (size_t)n < capacity && s < PSLOT_VT_SLOTS; s++) {
        for (unsigned i = 0; n > 0 && (size_t)n < capacity && i < pslot_callers; i++) {
            if (pslot_caller_table[i].slot == s) {
                int more =
                        snprintf(out + n, capacity - (size_t)n, " %u:%x:%llu", s, pslot_caller_table[i].rva,
                                 (unsigned long long)pslot_caller_table[i].count);
                if (more < 0) {
                    return 0;
                }
                n += more;
            }
        }
    }
    return n > 0 && (size_t)n < capacity ? n : 0;
}

/* ---- Checks ---- */

/* Every live pass: the call site and every seat as installed, last frame's updates done. */
static int pslot_check(uint64_t tick) {
    unsigned char *universe = NULL, *now = NULL;
    if (!pslot_hook_intact()) {
        return pslot_fail("hook_lost");
    }
    if (pslot_update_tick + 1 != tick) {
        /* X4 skips the call when its player has no PlayerController (9fe2b4): a dead slot 1 can be there, on
         * every client, as it is simulation state. Slots 2..N then update here, the frame after. */
        double now = 0;
        if (!pilot_slots[0].dead && !pfoot_walking()) {
            return pslot_fail("update_missing"); /* or walking (players/on_foot/pilot_foot.h) */
        }
        if (!pnat_fn.time(&now)) {
            return pslot_fail("update_time");
        }
        memcpy(&pslot_pass_now, &now, 8);
        pslot_pass_tick = tick;
        pslot_update_slots(now);
    }
    if (!read_local(X4B(pnat_base, VPL_UNIVERSE), &universe, 8) || !universe ||
        !read_local(universe + VPS_SINGLETON, &now, 8) || now != pslot_p1) {
        return pslot_fail("singleton_changed");
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        pslot_slot *s = &pslots[k];
        void *vtable = NULL;
        int refs = 0;
        if (!s->seated) {
            continue;
        }
        if (s->walking) {
            continue; /* on foot: no controller to check (pilot_foot_slots checks its FPC and parent) */
        }
        /* Docked (pslot_ctl_end): X4 ended its controller. The first pass after checks it was a docking. */
        if (s->docked) {
            if (!s->dock_checked) {
                if (!pilot_slots[k - 1].dead && pilot_slots[k - 1].found &&
                    pilot_slots[k - 1].found != s->ship) {
                    return pslot_fail("ship_lost");
                }
                if (!pfoot_ship_docks(s->ship)) {
                    return pslot_fail("controller_lost");
                }
                s->dock_checked = 1;
            }
            continue;
        }
        /* Seated while dead: in its suit (players/slots/pilot_death.h), which is not the slot's ship. */
        if (!pilot_slots[k - 1].dead &&
            (!pilot_slots[k - 1].resolved || pilot_slots[k - 1].object != s->ship)) {
            return pslot_fail("ship_lost");
        }
        if (pslot_controller_has(s->ship, 0, s->controller) != 1 || !read_local(s->controller, &vtable, 8) ||
            vtable != (void *)&s->vt.slots[0]) {
            return pslot_fail("controller_lost");
        }
        if (!read_local(s->player + 0x40, &refs, 4) || refs < 1) {
            return pslot_fail("player_lost");
        }
    }
    return 1;
}

/* ---- The pass and the replay ---- */

/* The slots' part of a pass (pnat_pass, every tick): 0 stops with 161. */
static int pslot_pass(uint64_t tick) {
    if (!pslot_armed) {
        return 1;
    }
    uint64_t take = pilot_start - PILOT_SUPPRESS_LEAD;
    if (pslot_failed) {
        return pslot_fail(pslot_why);
    }
    if (tick + 2 == take) {
        return pslot_construct_all(take);
    }
    if (tick + 1 == take) {
        return pslot_seat_all(take) &&
               pslot_enroll_late(tick, take); /* one enrolled at take+1: its player now */
    }
    if (tick >= take && tick <= pilot_stop) {
        if (!pslot_enroll_late(tick, take)) {
            return 0;
        }
        pslot_callers_drain();
        if (!pslot_check(tick)) {
            return 0;
        }
        prat_pass(); /* a seated slot's room below inroom: X4 recomputes it (pilot_room_attention) */
        amw_pass(tick); /* every player's mission waypoint from its active mission (mission_waypoint) */
        ofd_pass(tick); /* every player's mission offers discovered alike on every client (offer_discovery) */
        eev_pass(tick, take); /* ships whose engine-parameter refresh was lost get it back (engine_event) */
        pslot_stage = "live";
        return 1;
    }
    if (tick == pilot_stop + 1) {
        return pslot_release_all();
    }
    return 1;
}
/* After slot 1's replay (pstk_frame), every seated slot's events of this tick. */
static int pslot_replay(uint64_t tick) {
    double now = 0;
    if (!pslot_armed) {
        return 1;
    }
    if (!pnat_fn.time(&now)) {
        return pslot_fail("replay_time");
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        pslot_slot *s = &pslots[k];
        if (!s->seated || pilot_slots[k - 1].dead) {
            continue; /* a dead slot's records are consumed and ignored, in a suit too */
        }
        /* neutral while enrolled until its records at H+delay (hot join), and after a drop release frame */
        if (pilot_slot_silent(k, tick, pilot_delay) && pstk_slot_frames[k - 1].tick != tick) {
            continue;
        }
        if (pstk_slot_frames[k - 1].tick != tick) {
            return pslot_fail("replay_missing");
        }
        if (!pslot_enter(k)) {
            return pslot_fail("replay_scope");
        }
        int replayed = 0, left = 0;
        __try {
            replayed = pstk_slot_replay(k, now);
            if (replayed && scl_armed) {
                scl_frame_slot(k, now);
            }
            if (replayed && scm_armed) {
                scm_frame_slot(k, now);
            }
            if (replayed) {
                uirep_target_sweep(s->player);
            }
        } __finally {
            left = pslot_leave(k);
        }
        if (!left) {
            return pslot_fail("replay_leave");
        }
        if (!phelm_flush(k)) {
            return 0; /* the NPC pilot's signals of this replay, outside the scope (stop 225) */
        }
        if (!replayed) {
            return pslot_fail("replay_refused");
        }
        InterlockedIncrement64(&s->replays);
    }
    return 1;
}

/* ---- Arming and the stop ---- */

/* The most frames a stop found off the frame thread waits for the frame thread to release the seats. */
#define PSLOT_STOP_WAIT 120u
static unsigned pslot_stop_waits;
/* Arming (Lua, before the first admitted tick; pins checked by the caller). */
static int pslot_arm_using(unsigned mask) {
    if (pslot_armed) {
        return pslot_mask == (mask & ~1u) ? 1 : pstk_arm_refuse("slots_rerun");
    }
    if (!(mask & ~1u)) {
        return pstk_arm_refuse("slots_none");
    }
    if (pilot_start < PILOT_SUPPRESS_LEAD + 3) {
        return pstk_arm_refuse("slots_window"); /* the player needs take-2 >= 1 */
    }
    if (!vps_create || !vps_rng_word) {
        return pstk_arm_refuse("slots_factory");
    }
    if (!pslot_fn.update) {
        return pstk_arm_refuse("slots_fns");
    }
    memset(pslots, 0, sizeof(pslots));
    memset(pslot_getter_orig, 0, sizeof(pslot_getter_orig));
    pslot_mask = mask & ~1u;
    pslot_failed = 0;
    pslot_stage = "armed";
    pslot_why = "-";
    pslot_p1 = NULL;
    pslot_update_tick = 0;
    pslot_hook_installed = 0;
    memset(&pslot_refusal, 0, sizeof(pslot_refusal));
    pslot_refusals = pslot_switches = pslot_switch_back_fails = 0;
    pslot_callers = 0;
    pslot_caller_tail = (unsigned)pslot_caller_head;
    pslot_caller_dropped = 0;
    pslot_stop_waits = 0;
    pslot_canonical_gone = 0;
    pslot_leave_last = NULL;
    pslot_leave_fails = 0;
    pslot_leave_slot = 0;
    pslot_leave_parent_id = pslot_leave_at_id = 0;
    pslot_unseat_kept = 0;
    prat_reset();
    pslot_armed = 1;
    return 1;
}
/* An abnormal stop: release on the frame thread outside any scope, else leave the
 * seats working (their scopes stay correct) and say so. */
static void pslot_restore(void) {
    if (!pslot_armed) {
        return;
    }
    int seated = 0;
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        seated |= pslots[k].seated;
    }
    if (seated && pslot_frame_thread() && !pstk_scope_slot) {
        for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
            if (pslots[k].seated) {
                pslot_release(k);
            }
        }
        seated = 0;
        for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
            seated |= pslots[k].seated;
        }
    }
    if (!seated) {
        pslot_hook_uninstall();
    } else {
        pslot_stage = "left_seated";
    }
}
/* A failure found outside the pass (a fault in a presentation entry, a record refused): the seats
 * are the frame thread's to release, and stopping from the tick gate leaves them seated. Its next
 * pass stops instead (path_release), this gate lets the frames run for that long at most. */
static int pslot_stop_deferred(void) {
    int seated = 0;
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        seated |= pslots[k].seated;
    }
    return pslot_armed && seated && GetCurrentThreadId() != ui_thread &&
           ++pslot_stop_waits <= PSLOT_STOP_WAIT;
}

/* ---- Slot k's objects for other modules ---- */

/* For the local-player work (presentation of slot k on client k): slot k's player,
 * ship and PlayerController while seated (NULL otherwise; slot 1's are the singleton's). */
__attribute__((unused)) static void *vpl_slot_player(unsigned k) {
    return k >= 2 && k <= PILOT_SLOTS && pslots[k].seated ? pslots[k].player : NULL;
}
__attribute__((unused)) static void *vpl_slot_ship(unsigned k) {
    return k >= 2 && k <= PILOT_SLOTS && pslots[k].seated ? pslots[k].ship : NULL;
}
__attribute__((unused)) static void *vpl_slot_controller(unsigned k) {
    return k >= 2 && k <= PILOT_SLOTS && pslots[k].seated ? pslots[k].controller : NULL;
}
__attribute__((unused)) static int vpl_slot_seated(unsigned k) {
    return k >= 2 && k <= PILOT_SLOTS && pslots[k].seated;
}
