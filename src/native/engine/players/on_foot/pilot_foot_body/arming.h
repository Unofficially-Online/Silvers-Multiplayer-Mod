/* Pilot foot body, part: the parts' state; install, restore and arming. */

/* ---- The parts' state, declared here for the status row ---- */

/* players/on_foot/pilot_foot_transport.h: a slot's travel by X4's transporter. */
static int pftr_installed;
static volatile LONG64 pftr_notes, pftr_carried, pftr_skipped, pftr_idle;
static void pftr_install(int on);
/* players/on_foot/pilot_foot_doors.h: X4's doors open for a walking slot as for its own player. */
static int pfdoor_installed;
static volatile LONG64 pfdoor_asks, pfdoor_slot_asks, pfdoor_opened, pfdoor_other_room, pfdoor_far;
static void pfdoor_install(int on);
/* players/on_foot/pilot_foot_agent.h: a slot's player keeps its own crowd agent. */
static int pfagent_installed;
static volatile LONG64 pfagent_checks, pfagent_kept, pfagent_stale, pfagent_foreign, pfagent_removed,
        pfagent_none, pfagent_faults;
static void pfagent_install(int on);
/* players/on_foot/pilot_foot_people.h: people have their click body while any slot walks. */
static int pfppl_installed;
static volatile LONG64 pfppl_changes;
static volatile unsigned char pfppl_cell;
static void pfppl_install(int on);

/* ---- Install, restore and arming ---- */

/* The Move hooks, the room wrapper and the parts, all on or all off. */
static void pfbody_moves_install(int on) {
    pt_slot_enter = on ? pfbody_move_enter : NULL;
    pt_slot_leave = on ? pfbody_move_leave : NULL;
    pt_slot_parked = on ? pfbody_move_parked : NULL;
    pfbody_room_install(on);
    pt_slot_drive = on && pfbody_room_installed ? pfbody_move_drive : NULL;
    pftr_install(on);
    pfdoor_install(on && pfbody_room_installed);
    pfagent_install(on && pfbody_room_installed);
    pfppl_install(on && pfbody_room_installed);
}
/* An abnormal stop, before the seats' release: the bodies off on the frame thread outside any scope, else
 * kept and said so (the seats stay as well). */
static void pfbody_restore(void) {
    pfbody_moves_install(0);
    if (!pfbody_armed) {
        return;
    }
    if (pfbody_mask) {
        if (GetCurrentThreadId() != ui_thread || pstk_scope_slot) {
            pfbody_stage = "left_connected";
            return;
        } /* the guard stays: a body is in a room */
        for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
            (void)pfbody_disconnect_slot(k);
        }
        if (pfbody_mask) {
            pfbody_stage = "left_connected";
            return;
        }
    }
    if (!pfbody_kill_uninstall()) {
        pfbody_stage = "kill_left"; /* the site keeps the stub, which answers as X4 then */
    }
}
/* The pin table, the seat's call of X4's connect with the filter, and the kill guard's site; checked once. */
static int pfbody_pins(void) {
    if (!pfbody_pins_checked) {
        int ok = 1;
        for (unsigned i = 0; ok && i < sizeof(pfbody_pin_table) / sizeof(*pfbody_pin_table); i++) {
            if (!(ok = hash_ok(X4P(pfbody_pin_table[i].rva), pfbody_pin_table[i].size,
                               pfbody_pin_table[i].sha))) {
                pin_failed_rva = pfbody_pin_table[i].rva;
            }
        }
        /* 716670 passes this filter to this function (the seat); the filter object is the player slot's. */
        if (ok && !(ok = X4P(0x71673b)[0] == 0x48 && X4P(0x71673c)[0] == 0x8d && X4P(0x71673d)[0] == 0x15 &&
                         X4REL(0x716742u, *(const int32_t *)(X4P(0x71673e))) == PFBODY_FILTER &&
                         X4P(0x716745)[0] == 0xe8 &&
                         X4REL(0x71674au, *(const int32_t *)(X4P(0x716746))) == PFBODY_CONNECT)) {
            pin_failed_rva = 0x71673bu;
        }
        /* The kill guard's site: KillRecursive's first call, in one 16-byte block, its answer tested next. */
        if (ok && !(ok = !memcmp(X4P(PFBODY_KILL_SITE), pfbody_kill_bytes, sizeof(pfbody_kill_bytes)) &&
                         ((PFBODY_KILL_SITE + 4u) & ~15u) == (PFBODY_KILL_SITE & ~15u))) {
            pin_failed_rva = PFBODY_KILL_SITE;
        }
        pfbody_pins_checked = ok ? 1 : -1;
    }
    return pfbody_pins_checked == 1;
}
/* After gate.pilot_foot (and the stock slots), before the first tick; identical rerun 1. */
static int pfbody_arm_using(void) {
    if (pfbody_armed) {
        return 1;
    }
    if (!pfoot_armed) {
        return pstk_arm_refuse("bodies_without_foot");
    }
    if (!pslot_armed || !(pslot_mask & ~1u)) {
        return pstk_arm_refuse("bodies_without_slots");
    }
    if (!pfbody_connect || !pfbody_filter) {
        return pstk_arm_refuse("bodies_functions");
    }
    pfbody_failed = 0;
    pfbody_mask = 0;
    pfbody_parked = 0;
    pfbody_seated_since = 0;
    memset(pfbody_back, 0, sizeof(pfbody_back));
    pfbody_returns = pfbody_roomless = 0;
    pfbody_kill_installed = 0;
    pfbody_kill_off = pfbody_kill_spared = pfbody_kill_late = 0;
    pfbody_held = 0;
    memset(pfbody_no_camera, 0, sizeof(pfbody_no_camera));
    pfbody_moves_scoped = pfbody_moves_parked = pfbody_moves_plain = 0;
    pfbody_drives = pfbody_drive_skips = pfbody_rooms_held = pfbody_rooms_passed = 0;
    pfbody_rooms_moved = pfbody_rooms_home = pfbody_room_notices = 0;
    pfbody_moves_install(1);
    pfbody_stage = "armed";
    pfbody_why = "-";
    pfbody_armed = 1;
    return 1;
}
static int pfbody_arm(void) {
    if (!pfbody_armed) {
        if (stats.issued) {
            return pstk_arm_refuse("bodies_after_first_tick");
        }
        if (GetCurrentThreadId() != ui_thread) {
            return pstk_arm_refuse("thread");
        }
        if (!pfbody_pins()) {
            snprintf(pstk_arm_why, sizeof(pstk_arm_why), "pins_bodies:%x", pin_failed_rva);
            return 0;
        }
        /* The running process's filter object: its vtable is the player slot filter's, relocated. */
        const void *vtable = NULL;
        if (!pnat_base || !read_local(X4B(pnat_base, PFBODY_FILTER), &vtable, 8) ||
            vtable != (const void *)(X4B(pnat_base, PFBODY_FILTER_VTABLE))) {
            return pstk_arm_refuse("bodies_filter");
        }
        pfbody_connect = (pfbody_connect_fn)(X4P(PFBODY_CONNECT));
        pfbody_filter = X4B(pnat_base, PFBODY_FILTER);
        pfbody_mark = (pfbody_mark_fn)(X4P(PFBODY_MARK));
        pslot_unplace = pfbody_unplace;
        pfbody_attention = (pfbody_attention_fn)(X4P(
                PFBODY_ATTENTION_FN)); /* its entry may be the attention module's hook: called as it is */
    }
    return pfbody_arm_using();
}
