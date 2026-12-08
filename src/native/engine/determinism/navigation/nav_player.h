/* Player navigation upkeep: the player's own ship joins the nav cadence while the Agent flies it.
 * X4's player controller does its ship's navigation upkeep by a direct call the nav wrapper never sees, so
 * the player ship's refresh deadlines were per PC. The controller's slot entry points at a wrapper that,
 * when X4's own test picks the Agent branch (autopilot or parked controls), brackets the upkeep as nav does.
 * On in every session: native_gate_nav_player; needs native_gate_nav_cadence. Stop reason 95 (nav cadence's).
 * History: docs/native/history/nav_player.md */

/* How it works.
 * Each admitted call first re-states X4's authority test in X4's order (autopilot flag; flight control,
 * assist and highway; the ship's own flag). Agent-branch calls are bracketed by nav_cadence_enter and
 * nav_cadence_leave; manual calls pass straight through. The entry is swapped by compare-and-swap, so this
 * and the player observer exclude each other. */

/* Entry points (callers in core/gate.c).
 *   nav_player_arm()                    gate.nav_player: UI thread, after nav_cadence, before the first frame
 *   nav_player_move(self, time)         called by X4 through the PlayerController's swapped slot 33 entry
 *   nav_player_check()                  every gate tick: entry and pins unchanged, else stop 95
 *   nav_player_owned()                  the gate's checks of every patched site
 *   nav_player_restore()                at the stop; a foreign value stays
 *   nav_player_status(out, capacity)    gate.nav_player_status
 * The gate.* methods are in determinism/navigation/lua/nav_player_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_nav_player   on; needs native_gate_nav_cadence
 * Stop reason 95: an unreadable flag or ship, or the entry or the pinned code changed.
 * Status: calls by branch (manual, parked), the random word each upkeep drew (scoped, unscoped), rows. */

/* ---- X4's authority test ---- */

/* PlayerController vtable 0x2c39488 slot 33 */
#define NAV_PLAYER_ENTRY X4_RVA_PLAYER_CONTROLLER_VTABLE_FRAME_UPDATE
#define NAV_PLAYER_MOVE X4_RVA_PLAYER_CONTROLLER_FRAME_UPDATE /* PlayerController::vfunc33 */
#define NAV_PLAYER_HEAD 0x52u        /* prologue through movaps xmm7,xmm1 (0xd97ecf) */
#define NAV_PLAYER_HEAD_SHA "d64ba241e787c25c58da91288c68312ae3104604244d7d454bae839172e0f4e6"
#define NAV_PLAYER_BRANCH 0xd981bbu  /* cmp [0x2f4b7d8],r15; jne 0xd98470 */
#define NAV_PLAYER_CALL 0xd98470u    /* movaps xmm1,xmm7; mov rcx,rsi; call 0xea77f0 */
/* qword, nonzero: vfunc33 takes the Agent branch */
#define NAV_PLAYER_AUTOPILOT X4_RVA_PLAYER_AUTOPILOT_SHIP_ID
/* the rest of the authority test, through 0xd98201 */
#define NAV_PLAYER_TESTS X4_RVA_PLAYER_CONTROLLER_UPDATE_NAVIGATION_AUTHORITY_TEST
/* byte: flight control (0 while the controls are parked) */
#define NAV_PLAYER_FLIGHT X4_RVA_PLAYER_CONTROLLER_INPUT_FLIGHT_CONTROL
#define NAV_PLAYER_HIGHWAY X4_RVA_PLAYER_ON_HIGHWAY /* byte: on a highway */
#define NAV_PLAYER_ASSIST_SLOT 49u /* vtable +0x188: PlayerController vfunc49 0xd9bf70 (assist), argument 0 */
#define NAV_PLAYER_OWN X4_OFF_COMPONENT_IN_UNIVERSE /* ship byte: clear = the Agent moves it */
enum {
    NAV_PLAYER_MANUAL,
    NAV_PLAYER_PARKED,
    NAV_PLAYER_AUTOPILOTED
};
typedef void (*nav_player_fn)(void *, double);
typedef unsigned char (*nav_player_assist_fn)(void *, unsigned char);
static const unsigned char nav_player_branch[13] = {0x4c, 0x39, 0x3d, 0x16, 0x36, 0x1b, 0x02,
                                                    0x0f, 0x85, 0xa8, 0x02, 0x00, 0x00};
/* cmp [0x2f4b828],r15b; jne 0xd981f0; call [rax+0x188] (rcx this, edx 0); test al,al; je 0xd981f0;
 * cmp [0x6b661d0],r15b; je 0xd98470; mov rax,[rsi+0x28]; cmp [rax+0xd1],r15b; je 0xd98470 */
static const unsigned char nav_player_tests[57] = {
        0x44, 0x38, 0x3d, 0x59, 0x36, 0x1b, 0x02, 0x75, 0x1f, 0x48, 0x8b, 0x06, 0x33, 0xd2, 0x48,
        0x8b, 0xce, 0xff, 0x90, 0x88, 0x01, 0x00, 0x00, 0x84, 0xc0, 0x74, 0x0d, 0x44, 0x38, 0x3d,
        0xe6, 0xdf, 0xdc, 0x05, 0x0f, 0x84, 0x80, 0x02, 0x00, 0x00, 0x48, 0x8b, 0x46, 0x28, 0x44,
        0x38, 0xb8, 0xd1, 0x00, 0x00, 0x00, 0x0f, 0x84, 0x6f, 0x02, 0x00, 0x00};
static const unsigned char nav_player_call[11] = {0x0f, 0x28, 0xcf, 0x48, 0x8b, 0xce,
                                                  0xe8, 0x75, 0xf3, 0x10, 0x00};

/* ---- State ---- */

/* Set on the UI thread at arm and restore; nav_player_seen in the frame. */
static int nav_player_installed, nav_player_restored, nav_player_seen;
/* Interlocked. */
static volatile LONG64 nav_player_calls, nav_player_failures;
/* Counters of the MoveWorker in admitted frames. */
static uint64_t nav_player_admitted, nav_player_manual, nav_player_parked, nav_player_scoped,
        nav_player_unscoped, nav_player_drawn, nav_player_rows, nav_player_unmapped;
static nav_player_assist_fn nav_player_assist_override; /* tests only; NULL calls the controller's vfunc49 */
static uint64_t nav_player_tick = UINT64_MAX, nav_player_frame_admitted;
static nav_cadence_state nav_player_last;
static nav_player_fn nav_player_original_override; /* tests only; NULL runs PlayerController::vfunc33 */
static const char *nav_player_stage = "idle";

/* ---- Pins and X4's test, re-stated ---- */

static int nav_player_pins(void) {
    unsigned char branch[sizeof(nav_player_branch)], tests[sizeof(nav_player_tests)],
            call[sizeof(nav_player_call)];
    return hash_ok(X4P(NAV_PLAYER_MOVE), NAV_PLAYER_HEAD, NAV_PLAYER_HEAD_SHA) &&
           read_local(X4P(NAV_PLAYER_BRANCH), branch, sizeof(branch)) &&
           !memcmp(branch, X4EXPECT(NAV_PLAYER_BRANCH, nav_player_branch, sizeof(branch)), sizeof(branch)) &&
           read_local(X4P(NAV_PLAYER_TESTS), tests, sizeof(tests)) &&
           !memcmp(tests, X4EXPECT(NAV_PLAYER_TESTS, nav_player_tests, sizeof(tests)), sizeof(tests)) &&
           read_local(X4P(NAV_PLAYER_CALL), call, sizeof(call)) &&
           !memcmp(call, X4EXPECT(NAV_PLAYER_CALL, nav_player_call, sizeof(call)), sizeof(call));
}
/* vfunc33's authority test (0xd981bb..0xd98201), re-stated in its order: NAV_PLAYER_AUTOPILOTED, NAV_PLAYER_PARKED
 * (the Agent branch without the autopilot flag), NAV_PLAYER_MANUAL, or -1 when a flag or the ship is unreadable. */
static int nav_player_branch_of(void *self) {
    uint64_t autopilot = 0;
    unsigned char flight = 1, highway = 1, own = 1, *ship = NULL;
    if (!read_local(X4P(NAV_PLAYER_AUTOPILOT), &autopilot, 8)) {
        return -1;
    }
    if (autopilot) {
        return NAV_PLAYER_AUTOPILOTED;
    }
    if (!read_local(X4P(NAV_PLAYER_FLIGHT), &flight, 1)) {
        return -1;
    }
    if (!flight) {
        void **vtable = NULL;
        unsigned char assist;
        if (nav_player_assist_override) {
            assist = nav_player_assist_override(self, 0);
        } else {
            if (!read_local(self, &vtable, 8) || !vtable) {
                return -1;
            }
            assist = ((nav_player_assist_fn)vtable[NAV_PLAYER_ASSIST_SLOT])(self, 0);
        }
        if (assist) {
            if (!read_local(X4P(NAV_PLAYER_HIGHWAY), &highway, 1)) {
                return -1;
            }
            if (!highway) {
                return NAV_PLAYER_PARKED;
            }
        }
    }
    if (!x4_navigation_controller_read_owner_at((unsigned char *)self, &ship, 8) || !ship ||
        !read_local(ship + NAV_PLAYER_OWN, &own, 1)) {
        return -1;
    }
    return own ? NAV_PLAYER_MANUAL : NAV_PLAYER_PARKED;
}

/* ---- The player's row ---- */

/* The player controller's own state row (skipped when its ship is watched: the watch row has it). */
static void nav_player_row(const void *controller) {
    nav_cadence_sample a;
    unsigned char *ship = NULL;
    uint64_t runtime = 0, key = 0, saved;
    unsigned klass = 0;
    if (!nav_cadence_read(controller, &a)) {
        return;
    }
    if (!x4_navigation_controller_read_owner_at((const unsigned char *)controller, &ship, 8) || !ship ||
        !read_local(ship + 8, &runtime, 8) || !runtime || !(key = world_identity_key(runtime, &klass))) {
        ++nav_player_unmapped;
        return;
    }
    if ((saved = world_identity_lookup(runtime))) {
        for (unsigned i = 0; i < nav_cadence_watch_count; i++) {
            if (nav_cadence_watch_ids[i] == saved) {
                return;
            }
        }
    }
    nav_cadence_state now;
    nav_cadence_fixture_state(controller, &a, &now);
    if (nav_player_seen && nav_cadence_state_same(&now, &nav_player_last)) {
        return;
    }
    nav_player_seen = 1;
    nav_player_last = now;
    ++nav_player_rows;
    nav_cadence_push(0, key, &now);
}

/* ---- The wrapper ---- */

/* rng: the calling thread's current RNG word (NULL when unreadable). */
static void nav_player_run(nav_player_fn original, void *self, double time, const uint64_t *rng) {
    InterlockedIncrement64(&nav_player_calls);
    if (!stats.active || boot_phase != 3 || GetCurrentThreadId() != ui_thread) {
        original(self, time);
        return;
    }
    if (nav_player_tick != stats.issued) {
        nav_player_tick = stats.issued;
        nav_player_frame_admitted = 0;
    }
    ++nav_player_admitted;
    ++nav_player_frame_admitted;
    const int branch = nav_player_branch_of(self);
    if (branch < 0) {
        nav_player_stage = "unreadable";
        InterlockedIncrement64(&nav_player_failures);
        original(self, time);
        return;
    }
    if (branch == NAV_PLAYER_MANUAL) {
        ++nav_player_manual;
        original(self, time);
        return;
    }
    if (branch == NAV_PLAYER_PARKED) {
        ++nav_player_parked;
    }
    if (actor_all_ship_depth) {
        ++nav_player_scoped;
    } else {
        ++nav_player_unscoped;
    }
    uint64_t before = rng ? *rng : 0;
    nav_cadence_sample cadence;
    nav_cadence_enter(self, time, &cadence);
    original(self, time);
    if (rng && *rng != before) {
        ++nav_player_drawn;
    }
    nav_cadence_leave(self, &cadence, 1, 0);
    if (cadence.valid) {
        nav_player_row(self);
    }
}
/* noinline keeps the TEB read out of the caller. */
static __attribute__((noinline)) void nav_player_move(void *self, double time) {
    nav_player_run(nav_player_original_override ? nav_player_original_override
                                                : (nav_player_fn)(X4P(NAV_PLAYER_MOVE)),
                   self, time, actor_all_tls_rng());
}

/* ---- Arm, check, restore ---- */

static void nav_player_move(void *self, double time);
static int nav_player_owned(void) {
    return !nav_player_installed || *(void *volatile *)(X4P(NAV_PLAYER_ENTRY)) == (void *)nav_player_move;
}
/* After native_gate_nav_cadence (and its probe init), before the first admitted frame. */
static int nav_player_arm(void) {
    if (nav_player_installed) {
        return stats.active && nav_cadence_installed; /* Identical rerun after a loading-UI reload. */
    }
    if (!nav_cadence_installed || !stats.active || (boot_mode && boot_phase) || stats.issued ||
        GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (GetModuleHandleW(L"x4lan_fixedtick_64.dll")) {
        nav_player_stage = "foreign_module";
        return 0;
    }
    if (!nav_player_pins()) {
        nav_player_stage = "pins";
        return 0;
    }
    if (!script_rng_slot_swap(NAV_PLAYER_ENTRY, X4P(NAV_PLAYER_MOVE), (void *)nav_player_move)) {
        nav_player_stage = "entry";
        return 0;
    }
    nav_player_calls = nav_player_failures = 0;
    nav_player_admitted = nav_player_manual = nav_player_parked = nav_player_scoped = nav_player_unscoped =
            nav_player_drawn = 0;
    nav_player_rows = nav_player_unmapped = nav_player_frame_admitted = 0;
    nav_player_tick = UINT64_MAX;
    nav_player_seen = 0;
    nav_player_installed = 1;
    nav_player_restored = 0;
    nav_player_stage = "armed";
    return 1;
}
/* Main-thread tick check; any failure stops the gate with reason 95. */
static int nav_player_check(void) {
    if (InterlockedCompareExchange64(&nav_player_failures, 0, 0)) {
        return 0;
    }
    const char *why = !nav_player_owned() ? "entry_changed" : !nav_player_pins() ? "block_changed" : NULL;
    if (why) {
        nav_player_stage = why;
        InterlockedIncrement64(&nav_player_failures);
        return 0;
    }
    return 1;
}
static void nav_player_restore(void) {
    if (!nav_player_installed) {
        return;
    }
    if (!script_rng_slot_swap(NAV_PLAYER_ENTRY, (void *)nav_player_move, X4P(NAV_PLAYER_MOVE))) {
        return; /* a foreign value stays */
    }
    nav_player_installed = 0;
    nav_player_restored = 1;
}

/* ---- Status ---- */

static int nav_player_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", nav_player_installed);
    status_u64(&row, "frame", nav_player_tick == UINT64_MAX ? 0 : nav_player_tick);
    status_u64(&row, "frame_calls", nav_player_tick == stats.issued ? nav_player_frame_admitted : 0);
    status_i64(&row, "calls", nav_player_calls);
    status_u64(&row, "admitted", nav_player_admitted);
    status_u64(&row, "manual", nav_player_manual);
    status_u64(&row, "parked", nav_player_parked);
    status_u64(&row, "scoped", nav_player_scoped);
    status_u64(&row, "unscoped", nav_player_unscoped);
    status_u64(&row, "drawn", nav_player_drawn);
    status_u64(&row, "rows", nav_player_rows);
    status_u64(&row, "unmapped", nav_player_unmapped);
    status_int(&row, "restored", nav_player_restored);
    status_text(&row, "stage", nav_player_stage);
    status_i64(&row, "failures", nav_player_failures);
    return status_end(&row);
}
