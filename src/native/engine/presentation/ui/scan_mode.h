/* Scan mode: X4's scan mode and a ship's deep scan work for every player, the same on every client.
 * X4's mode is the player's activity and its scripts hear player 1 only; the deep scan's progress runs in
 * a per-frame update that players 2..N do not have, and it asks for the local player's target.
 * The mode's key rides the stock record into X4's handler; each slot's replay steps the deep scan.
 * Turn on: native_gate_scan_mode (on in every session); the deep scan also needs the replay's flight family.
 * Limits: on purpose the target need not stay ahead of the ship, and a new target does not abort the scan.
 * History: docs/native/history/scan_mode.md */

/* Entry points (callers in core/gate.c unless named; the Lua surface is presentation/ui/lua/scan_mode_lua.h).
 *   scm_arm()                       gate.scan_mode(1): after the stock slots and the UI replay, before
 *                                   tick (main thread); an identical re-arm after a UI reload answers 1
 *   scm_frame_slot(k, now)          players/slots/pilot_slots.h: slot k's replay, inside its scope
 *   scm_scan_step(player, now)      players/input/pilot_native.h for slot 1; scm_frame_slot for slots 2..N
 *   scm_scan_script()               gate.scan_start: the UI replay's scripted op 'scan_start'
 *   scm_scan_diag(out, capacity)    gate.scan_diag: a diagnosis of X4's can-scan test, for scripted tests
 *   scm_stop()                      at the stop: X4's two jumps back
 *   scm_status(out, capacity)       gate.scan_mode_status: the SCAN_MODE row
 * Its state flags (scm_armed, scm_scan_on, scm_ship, the counters) are declared in
 * players/input/pilot_stock.h, which reads them first. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_scan_mode   default on; needs the stock slots and the UI replay's travel family */

/* ---- Pins ---- */

#define SCM_ACTIVITY 0x6ab4u
#define SCM_SCAN 3
#define SCM_KEY_CASE 0xd86d53u
#define SCM_KEY_CASE_SIZE 0x9cu
#define SCM_KEY_CASE_SHA "bfbd767706cc68915c6d19627f429f78522c2c4f051bac1c7418cfba7169f224"
#define SCM_TARGET 0x8a668u /* the scanned component, 0: no scan */
#define SCM_PROGRESS 0x8a678u /* float 0..1 */
#define SCM_LEVEL 0x8a67cu /* the level the finish discovers the target at */
#define SCM_GRACE 0x8a680u /* double: the time the scan is lost at while off target, -1 on target */
#define SCM_ALIVE 0xd1u /* component: in the world */
#define SCM_BLOCK 0x712c27u /* X4's per-frame progress, to 0x712f19 */
#define SCM_BLOCK_SIZE 0x2f2u
#define SCM_BLOCK_SHA "8414260d8ecf083d389b0a83a07efd12ade5af9c17864142f72885884c5b9e5f"
#define SCM_SKIP_TESTS 0x712c34u /* je 0x712c8c -> jmp: no abort tests */
#define SCM_SKIP_BODY 0x712c90u /* je 0x712f15 -> jmp: no progress, no finish */
#define SCM_CAN 0x734e50u
#define SCM_CAN_SIZE 0x1a5u
#define SCM_CAN_SHA "95ee1ae213c58b98a04e8ba2312d6b27093437a50f115ae06131592e3ce4dbf0"
#define SCM_ABORT 0x735330u
#define SCM_ABORT_SIZE 0x220u
#define SCM_ABORT_SHA "88e12c0e552ccbcd8acdc50bcbc457df113c54bb853742711569a8ca910c6694"
#define SCM_FINISH 0x735550u
#define SCM_FINISH_SIZE 0x32du
#define SCM_FINISH_SHA "72ca6825a7f910dcf7a0f24e00fb5d35fa560b4c2edfceaa8c71f24cf43c6e59"
#define SCM_GRACE_SECONDS 2.0 /* 0x2cbe920 */
#define SCM_RATE 0.5 /* 0x2cbe430: progress per second on target */
typedef struct {
    unsigned char (*can)(void *, void *, unsigned char);
    void (*abort)(void *);
    void (*finish)(void *, void *, int);
} scm_fns;
static const unsigned char scm_tests_was[2] = {0x74, 0x56}, scm_tests_off[2] = {0xeb, 0x56};
static const unsigned char scm_body_was[6] = {0x0f, 0x84, 0x7f, 0x02, 0x00, 0x00},
                           scm_body_off[6] = {0xe9, 0x80, 0x02, 0x00, 0x00, 0x90};

/* ---- State (main thread) ---- */

static scm_fns scm_fn;
static int scm_pins_checked, scm_scan_pins_checked, scm_patched;
static uint64_t scm_scan_ticks, scm_scan_finished, scm_scan_aborted, scm_scan_lost;
static const char *scm_why = "-", *scm_scan_why = "-";
/* The key's case in X4's handler. */
static int scm_pins(void) {
    if (!scm_pins_checked) {
        scm_pins_checked = hash_ok(X4P(SCM_KEY_CASE), SCM_KEY_CASE_SIZE, SCM_KEY_CASE_SHA) ? 1 : -1;
    }
    return scm_pins_checked == 1;
}
/* The deep scan's block, X4's can-scan, abort and finish, and the block's two constants. */
static int scm_scan_pins(void) {
    if (!scm_scan_pins_checked) {
        const double grace = SCM_GRACE_SECONDS;
        const float rate = (float)SCM_RATE;
        double image_grace = 0;
        float image_rate = 0;
        scm_scan_pins_checked =
                hash_ok(X4P(SCM_BLOCK), SCM_BLOCK_SIZE, SCM_BLOCK_SHA) &&
                                hash_ok(X4P(SCM_CAN), SCM_CAN_SIZE, SCM_CAN_SHA) &&
                                hash_ok(X4P(SCM_ABORT), SCM_ABORT_SIZE, SCM_ABORT_SHA) &&
                                hash_ok(X4P(SCM_FINISH), SCM_FINISH_SIZE, SCM_FINISH_SHA) &&
                                read_local(X4P(0x2cbe920u), &image_grace, 8) && image_grace == grace &&
                                read_local(X4P(0x2cbe430u), &image_rate, 4) && image_rate == rate
                        ? 1
                        : -1;
    }
    return scm_scan_pins_checked == 1;
}

/* ---- The mode and the deep scan per slot ---- */

static int scm_mode_on(unsigned slot) {
    const unsigned char *player =
            scm_armed && slot >= 1 && slot <= PILOT_SLOTS ? uirep_slot_player(slot) : NULL;
    int activity = 0;
    return player && read_local(player + SCM_ACTIVITY, &activity, 4) && activity == SCM_SCAN;
}
/* One player's scan at its slot's replay of the tick: slot 1 canonical, slot k inside its scope. */
static int scm_scan_step(unsigned char *player, double now) {
    unsigned char *target = NULL;
    float progress = 0.0f;
    double grace = -1.0;
    int level = 0;
    unsigned char alive = 0;
    if (!scm_scan_on || !player || !read_local(player + SCM_TARGET, &target, 8) || !target) {
        return 1;
    }
    if (!read_local(player + SCM_PROGRESS, &progress, 4) || !read_local(player + SCM_GRACE, &grace, 8) ||
        !read_local(player + SCM_LEVEL, &level, 4)) {
        return 1;
    }
    ++scm_scan_ticks;
    if (!read_local(target + SCM_ALIVE, &alive, 1) || !alive) {
        scm_fn.abort(player);
        ++scm_scan_lost;
        return 1;
    }
    /* X4's test is "can this scan start": it says no for a target the player already scans, so the field is
     * emptied for the question. */
    const void *none_target = NULL;
    unsigned char on = 0;
    memcpy(player + SCM_TARGET, &none_target, 8);
    on = scm_fn.can(player, target, 0);
    memcpy(player + SCM_TARGET, &target, 8);
    if (on) {
        const double none = -1.0;
        progress += (float)(gate_step_dt() * SCM_RATE); /* the step's game time (SETA: session/seta.h) */
        memcpy(player + SCM_PROGRESS, &progress, 4);
        memcpy(player + SCM_GRACE, &none, 8);
        if (progress >= 1.0f) {
            scm_fn.finish(player, target, level);
            ++scm_scan_finished;
        }
        return 1;
    }
    if (grace <= -0.9999) {
        grace = now + SCM_GRACE_SECONDS;
        memcpy(player + SCM_GRACE, &grace, 8);
        return 1;
    }
    if (now > grace) {
        scm_fn.abort(player);
        ++scm_scan_aborted;
    }
    return 1;
}
/* One slot's step at its replay of the tick, inside its scope (slots 2..N; player 1 has md/modes.xml for the
 * mode and its scan step in players/input/pilot_native.h). */
static int scm_frame_slot(unsigned k, double now) {
    if (!scm_armed || k < 2 || k > PILOT_SLOTS) {
        return 1;
    }
    pslot_slot *s = &pslots[k];
    int activity = 0;
    if (s->player) {
        scm_scan_step(s->player, now);
    }
    if (!s->player || !read_local(s->player + SCM_ACTIVITY, &activity, 4) || activity != SCM_SCAN) {
        scm_ship[k] = 0;
        return 1;
    }
    if (!scm_ship[k]) {
        scm_ship[k] = s->runtime; /* a joiner: the mode came with the world */
    }
    if (!s->walking && s->runtime && s->runtime == scm_ship[k]) {
        return 1;
    }
    uirep_set_activity(s, 0);
    scm_ship[k] = 0;
    ++scm_left;
    return 1;
}
/* This client's player starts the scan of its soft target, through the wrapper the UI's scan action ends in.
 * The target is read from this client's own slot's player; the wrapper is handed the universe's player, as
 * X4's UI hands it (outside a scope that is player 1 on every client; the replay runs it for the capturing
 * slot). */
static int scm_scan_script(void) {
    const unsigned char *own = uirep_slot_player(stats.slot);
    unsigned char *component = NULL;
    uint64_t target = 0;
    if (!scm_scan_on || !own || !pnat_player() || !read_local(own + PRES_TARGET, &target, 8) || !target ||
        !(component = uirep_component(target))) {
        return 0;
    }
    return uirep_call_scan_start((uint64_t)(uintptr_t)pnat_player(), (uint64_t)(uintptr_t)component, 0, 0, 0,
                                 0, 0, 0) != 0;
}

/* ---- Diagnosis ---- */

/* What X4's can-scan test would find for this client's player and its soft target, part by part: its control,
 * the controlled ship, the ship's scan capability, the view, the target's state flags, the test itself. */
static int scm_scan_diag(char *out, size_t capacity) {
    unsigned char *player = (unsigned char *)(uintptr_t)uirep_slot_player(stats.slot), *component = NULL,
                  *ship = NULL, *first = NULL, *table = NULL;
    uint64_t target = 0;
    int n = 0, control = -1, held = 0, match = 0, bit = -1, view = -1, can = -1;
    uint32_t index[2] = {0, 0}, flags[2] = {0, 0};
    void *scanned = NULL;
    unsigned char *const tls =
            (unsigned char *)event_order_tls(); /* outside the guarded block (see its note) */
    if (!player || !read_local(player + PRES_TARGET, &target, 8) || !target ||
        !(component = uirep_component(target))) {
        status_row row = status_begin(out, capacity);
        status_int(&row, "player", player != NULL);
        status_hex_u64(&row, "target", target);
        status_text(&row, "component", "0");
        return status_length(&row);
    }
    __try {
        void **vt = *(void ***)player;
        unsigned char **at = NULL, **end = NULL;
        control = ((unsigned char (*)(void *, int))vt[0x1c50 / 8])(player, 0) != 0;
        memcpy(&at, player + 0x308, 8);
        memcpy(&end, player + 0x310, 8);
        for (; at && at < end; at++) {
            if (*at) {
                if (!first) {
                    first = *at;
                }
                ++held;
            }
        }
        for (ship = *(unsigned char **)(player + 0x70); ship; ship = *(unsigned char **)(ship + 0x70)) {
            if (((unsigned char (*)(void *, int))(*(void ***)ship)[0x11e8 / 8])(ship, 0x70)) {
                break;
            }
        }
        match = ship && ship == first;
        if (ship && read_local(X4P(0x38f0868u), &table, 8) && table) {
            const unsigned char c = table[0x16c];
            uint64_t have = 0;
            memcpy(&have, ship + 0x450, 8);
            bit = c == 0xff ? 0 : (int)((have >> c) & 1u);
        }
        if (tls) {
            memcpy(&view, tls + 0x314, 4);
        }
        memcpy(&index[0], X4P(0x38f4eb4u), 4);
        memcpy(&index[1], X4P(0x38f4ee0u), 4);
        for (unsigned i = 0; i < 2; i++) {
            if (index[i] < 8) {
                memcpy(&flags[i], component + ((size_t)index[i] << 7) + 0x11c, 4);
            }
        }
        memcpy(&scanned, player + SCM_TARGET, 8);
        if (scm_fn.can) {
            const void *none = NULL;
            memcpy(player + SCM_TARGET, &none, 8);
            can = scm_fn.can(player, component, 0) != 0;
            memcpy(player + SCM_TARGET, &scanned, 8);
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        n = -1;
    }
    if (n < 0) {
        status_row row = status_begin(out, capacity);
        status_word(&row, "fault");
        return status_length(&row);
    }
    {
        status_row row = status_begin(out, capacity);
        status_int(&row, "control", control);
        status_key(&row, "held");
        status_append_int(&row, held);
        status_append_text(&row, "/");
        status_append_int(&row, match);
        status_int(&row, "bit", bit);
        status_key(&row, "view");
        status_append_int(&row, view);
        status_append_text(&row, "/");
        status_append_uint(&row, index[0]);
        status_append_text(&row, "/");
        status_append_uint(&row, index[1]);
        status_key(&row, "flags");
        status_append_hex_digits(&row, flags[0], 8);
        status_append_text(&row, "/");
        status_append_hex_digits(&row, flags[1], 8);
        status_int(&row, "scanning", scanned == (void *)component);
        status_int(&row, "can", can);
        return status_length(&row);
    }
}

/* ---- Arming and stop ---- */

static void scm_scan_off(void) {
    if (scm_patched & 2) {
        if (pview_cas(SCM_SKIP_BODY, scm_body_off, scm_body_was, sizeof(scm_body_was))) {
            scm_patched &= ~2;
        }
    }
    if (scm_patched & 1) {
        if (pview_cas(SCM_SKIP_TESTS, scm_tests_off, scm_tests_was, sizeof(scm_tests_was))) {
            scm_patched &= ~1;
        }
    }
    scm_scan_on = 0;
}
/* The deep scan's part of the arming: without the flight family or its pins the mode alone is armed. */
static void scm_scan_arm(void) {
    scm_scan_ticks = scm_scan_finished = scm_scan_aborted = scm_scan_lost = 0;
    if (!(uirep_families & UIREP_FAMILY_FLIGHT)) {
        scm_scan_why = "needs_flight";
        return;
    }
    if (!scm_scan_pins()) {
        scm_scan_why = "pins";
        return;
    }
    scm_fn.can = (unsigned char (*)(void *, void *, unsigned char))(X4P(SCM_CAN));
    scm_fn.abort = (void (*)(void *))(X4P(SCM_ABORT));
    scm_fn.finish = (void (*)(void *, void *, int))(X4P(SCM_FINISH));
    if (pview_cas(SCM_SKIP_TESTS, scm_tests_was, scm_tests_off, sizeof(scm_tests_off))) {
        scm_patched |= 1;
    }
    if ((scm_patched & 1) && pview_cas(SCM_SKIP_BODY, scm_body_was, scm_body_off, sizeof(scm_body_off))) {
        scm_patched |= 2;
    }
    if (scm_patched != 3) {
        scm_scan_off();
        scm_scan_why = "patch";
        return;
    }
    scm_scan_on = 1;
    scm_scan_why = "-";
}
/* gate.scan_mode(1): after the stock slots and the UI replay, before the first tick. */
static int scm_arm(void) {
    if (scm_armed) {
        return stats.active != 0; /* an identical re-arm after a loading-UI reload */
    }
    if (!stats.active || stats.issued || GetCurrentThreadId() != ui_thread) {
        scm_why = "late_or_thread";
        return 0;
    }
    if (!pnat_armed || pnat_mode != PNAT_MODE_STOCK || !uirep_armed ||
        !(uirep_families & UIREP_FAMILY_TRAVEL)) {
        scm_why = "needs_stock_and_travel";
        return 0;
    }
    if (!scm_pins()) {
        scm_why = "pins";
        return 0;
    }
    memset(scm_ship, 0, sizeof(scm_ship));
    scm_starts = scm_stops = scm_unavailable = scm_left = 0;
    scm_armed = 1;
    scm_why = "-";
    scm_scan_arm();
    return 1;
}
static void scm_stop(void) {
    scm_scan_off();
    scm_armed = 0;
    memset(scm_ship, 0, sizeof(scm_ship));
}

/* ---- Status ---- */

static int scm_status(char *out, size_t capacity) {
    char slots[PILOT_SLOTS * 96 + 2] = "-";
    int k = 0; /* a slot's text stays below 96 bytes, so the append never passes the end */
    for (unsigned i = 0; i < PILOT_SLOTS && i < pilot_slot_count && (size_t)k + 96 <= sizeof(slots); i++) {
        const unsigned char *player = scm_armed ? uirep_slot_player(i + 1) : NULL;
        void *target = NULL;
        float progress = 0.0f;
        if (player) {
            read_local(player + SCM_TARGET, &target, 8);
            read_local(player + SCM_PROGRESS, &progress, 4);
        }
        k += snprintf(slots + k, sizeof(slots) - (size_t)k, "%s%u:%d/%d/%.2f", i ? "," : "", i + 1,
                      scm_mode_on(i + 1), target != NULL, (double)(target ? progress : 0.0f));
    }
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", scm_armed);
    status_text(&row, "slots", slots);
    status_u64(&row, "starts", scm_starts);
    status_u64(&row, "stops", scm_stops);
    status_u64(&row, "left", scm_left);
    status_u64(&row, "unavailable", scm_unavailable);
    status_text(&row, "why", scm_why);
    status_key(&row, "scan");
    status_append_int(&row, scm_scan_on);
    status_append_text(&row, "/");
    status_append_u64(&row, scm_scan_ticks);
    status_append_text(&row, "/");
    status_append_u64(&row, scm_scan_finished);
    status_append_text(&row, "/");
    status_append_u64(&row, scm_scan_aborted);
    status_append_text(&row, "/");
    status_append_u64(&row, scm_scan_lost);
    status_text(&row, "scan_why", scm_scan_why);
    return status_end(&row);
}
