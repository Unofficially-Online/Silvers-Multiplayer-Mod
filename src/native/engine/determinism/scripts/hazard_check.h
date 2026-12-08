/* Hazard check: every player's hazardous-region check and its warning click run on the tick grid.
 * X4 checks once a real second at a phase each PC sets at load; a check posts Betty's warning signal (a new
 * runtime ID) and the click draws from the player's RNG, so clients parted near a hazard.
 * On in every session: native_gate_hazard_check (needs native_gate_player_timer); off in mixed
 * Windows/Linux sessions (no Linux twin).
 * Limits: once a game second at most; a pin or the timer's wrapper lost stops the session (stop 253).
 * History: docs/native/history/hazard_check.md */

/* How it works.
 * players/player_timer.h wraps the Move X4 runs for every player object. Before each call the check's and the
 * click's deadlines become X4's "check now" on a tick where tick % tick_hz == 0, else real time + 1.0.
 * So a check, and a click with its draw, come only on those ticks, the same on every client, a joiner too.
 * On a check tick a music hold within HZC_TIE of real time is set to real time.
 * Calls outside an admitted tick get the blocking values. After the stop, X4's schedule resumes in a second. */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/lua/hazard_check_lua.h.
 *   hzc_arm()                         gate.hazard_check: before the first admitted frame, after the player timer
 *   hzc_before / hzc_after(self, tick, index)   players/player_timer.h's Move wrapper, around each call
 *   hzc_check()                       every gate tick; 0 stops the gate (HZC_STOP_REASON)
 *   hzc_restore()                     at the stop, before the player timer's restore
 *   hzc_status(out, capacity)         the HAZARD_CHECK status row
 *   hzc_moving, hzc_post_*, hzc_click_*   shared with players/slots/pilot_death.h, which patches two sites
 *                                     inside the pinned block */

/* ---- X4 facts ---- */

#define HZC_BLOCK 0x711cbcu /* U::Player::vfunc674: the clock call .. the click's re-arm (through 0x712101) */
#define HZC_BLOCK_SIZE 0x445u
#define HZC_BLOCK_SHA "510c7ff5166651773abafa2100dceb0d572e5c5a616c05f672ef66251b2cf51d"
#define HZC_INIT 0x6fae1bu /* the constructor: -1.0 into +0x8a4d8, +0x8a4e0, +0x8a4f0, +0x8a4f8 */
#define HZC_INIT_SIZE 0x26u
#define HZC_INIT_SHA "03435aee53a1f81a10fa418ab7506f5e5cb8b6c0ab702033f9b7811b8ef0a57d"
#define HZC_CLOCK 0xe9f90u /* TimerBase's real time under its lock */
#define HZC_CLOCK_SIZE 0x39u
#define HZC_CLOCK_SHA "ae6892af6cb95a48d9756135fc891531d4f3aefceb69dc7b9f6d88a965f1cf19"
#define HZC_DUE X4_OFF_PLAYER_HAZARD_CHECK_DUE /* Player: the hazard check's deadline (real time) */
#define HZC_CLICK_DUE X4_OFF_PLAYER_HAZARD_CLICK_DUE /* Player: the warning click's deadline (real time) */
/* Player: the click interval of the last check, -1.0 outside warning distance */
#define HZC_INTERVAL X4_OFF_PLAYER_HAZARD_CLICK_INTERVAL
#define HZC_HOLD X4_OFF_PLAYER_REGION_MUSIC_HOLD /* Player: the region music's hold (real time) */
#define HZC_NOW (-1.0) /* X4's own value for "check now" (the constructor's) */
#define HZC_TIE 1e-6
#define HZC_INDEXES 10u /* 0 (no place) and the timer's table (PT_OBJECTS) */
#define HZC_STOP_REASON 253u

/* ---- State ---- */

typedef double (*hzc_clock_fn)(void);
static int hzc_installed, hzc_restored;
static volatile LONG64 hzc_failures;
static uint64_t hzc_calls, hzc_admitted, hzc_blocked, hzc_checks, hzc_warnings, hzc_clicks, hzc_held,
        hzc_unreadable, hzc_last_check, hzc_set;
static uint64_t hzc_index_checks[HZC_INDEXES], hzc_index_clicks[HZC_INDEXES], hzc_index_tick[HZC_INDEXES];
static double hzc_wrote_due,
        hzc_wrote_click; /* what the last before wrote (one call at a time: the UI thread) */
static int hzc_wrote, hzc_wrote_due_tick;
static hzc_clock_fn hzc_clock_override; /* tests only; NULL reads X4's clock */
static const char *hzc_stage = "idle";

/* ---- Pins ---- */

/* Two sites of the block are re-pointed for players 2..N (players/slots/pilot_death.h, the computer's player signals and the
 * warning's click): the six bytes before the signal post's call (mov rdx,rsi; mov rcx,rdi at HZC_POST_MOVS) become a
 * jump to a stub of that module, and the click's sound call (HZC_CLICK_CALL) a call of its wrapper. The block's hash
 * reads each as X4's while it is exactly that patch (hzc_post_patched / hzc_click_patched, set when it is made). */
#define HZC_POST_MOVS 0x711e58u
#define HZC_CLICK_CALL 0x7120c5u
static const unsigned char hzc_post_original[6] = {0x48, 0x8b, 0xd6, 0x48, 0x8b, 0xcf};
static unsigned char hzc_post_patched[6], hzc_click_original[5], hzc_click_patched[5];
static int hzc_post_ours, hzc_click_ours;
static int hzc_block_ok(void) {
    if (!hzc_post_ours && !hzc_click_ours) {
        return hash_ok(X4P(HZC_BLOCK), HZC_BLOCK_SIZE, HZC_BLOCK_SHA);
    }
    unsigned char copy[HZC_BLOCK_SIZE];
    if (!read_local(X4P(HZC_BLOCK), copy, HZC_BLOCK_SIZE)) {
        return 0;
    }
    unsigned char *const post = copy + (HZC_POST_MOVS - HZC_BLOCK), *const click = copy + (HZC_CLICK_CALL -
                                                                                           HZC_BLOCK);
    if (hzc_post_ours && !memcmp(post, hzc_post_patched, sizeof(hzc_post_patched))) {
        memcpy(post, hzc_post_original, sizeof(hzc_post_original));
    }
    if (hzc_click_ours && !memcmp(click, hzc_click_patched, sizeof(hzc_click_patched))) {
        memcpy(click, hzc_click_original, sizeof(hzc_click_original));
    }
    return hash_ok(copy, HZC_BLOCK_SIZE, HZC_BLOCK_SHA);
}
/* The player object whose Move runs now (the timer's wrapper, below; NULL between them): the click's wrapper asks. */
static void *hzc_moving;
static int hzc_pins(void) {
    return hzc_block_ok() && hash_ok(X4P(HZC_INIT), HZC_INIT_SIZE, HZC_INIT_SHA) &&
           hash_ok(X4P(HZC_CLOCK), HZC_CLOCK_SIZE, HZC_CLOCK_SHA);
}

/* ---- The tick grid ---- */

static unsigned hzc_hz(void) {
    return gate_tick_hz ? gate_tick_hz : 30u;
}
/* A check tick for this object: once a game second, once per object (index 0: no place, no once-rule). */
static int hzc_due(uint64_t tick, unsigned index) {
    if (!tick || tick % hzc_hz()) {
        return 0;
    }
    return index >= HZC_INDEXES || !index || hzc_index_tick[index] != tick;
}
static void hzc_before(void *self, uint64_t tick, unsigned index) {
    ++hzc_calls;
    hzc_wrote = 0;
    hzc_moving = self;
    unsigned char *p = (unsigned char *)self;
    double due = 0, click = 0, hold = 0;
    if (!p || !read_local(p + HZC_DUE, &due, 8) || !read_local(p + HZC_CLICK_DUE, &click, 8) ||
        !read_local(p + HZC_HOLD, &hold, 8)) {
        ++hzc_unreadable;
        return;
    }
    const double real = (hzc_clock_override ? hzc_clock_override : (hzc_clock_fn)(void *)(X4P(HZC_CLOCK)))();
    if (!isfinite(real)) {
        ++hzc_unreadable;
        return;
    }
    const int now = hzc_due(tick, index);
    if (tick) {
        ++hzc_admitted;
    } else {
        ++hzc_blocked;
    }
    hzc_wrote_due = hzc_wrote_click = now ? HZC_NOW : real + 1.0;
    if (now && isfinite(hold) && fabs(real - hold) <= HZC_TIE && hold != real) {
        memcpy(p + HZC_HOLD, &real, 8);
        ++hzc_held;
    }
    memcpy(p + HZC_DUE, &hzc_wrote_due, 8);
    memcpy(p + HZC_CLICK_DUE, &hzc_wrote_click, 8);
    hzc_wrote = 1;
    hzc_wrote_due_tick = now;
}
static void hzc_after(void *self, uint64_t tick, unsigned index) {
    hzc_moving = NULL;
    if (!hzc_wrote) {
        return;
    }
    hzc_wrote = 0;
    unsigned char *p = (unsigned char *)self;
    double due = 0, click = 0, interval = -1.0;
    if (!read_local(p + HZC_DUE, &due, 8) || !read_local(p + HZC_CLICK_DUE, &click, 8) ||
        !read_local(p + HZC_INTERVAL, &interval, 8)) {
        ++hzc_unreadable;
        return;
    }
    const int checked = memcmp(&due, &hzc_wrote_due, 8) != 0,
              clicked = memcmp(&click, &hzc_wrote_click, 8) != 0;
    const int warned = checked && interval > -0.9999;
    const unsigned slot = index < HZC_INDEXES ? index : 0;
    if (hzc_wrote_due_tick && tick && slot) {
        hzc_index_tick[slot] = tick;
    }
    if (checked) {
        ++hzc_checks;
        ++hzc_index_checks[slot];
        hzc_last_check = tick;
    }
    if (warned) {
        ++hzc_warnings;
    }
    if (clicked) {
        ++hzc_clicks;
        ++hzc_index_clicks[slot];
    }
    if (tick && (checked || clicked)) {
        hzc_set = lockstep_mix(hzc_set ^
                               lockstep_mix(tick ^ ((uint64_t)slot << 40) ^ ((uint64_t)checked << 48) ^
                                            ((uint64_t)warned << 49) ^ ((uint64_t)clicked << 50)));
    }
}

/* ---- Arm, check, restore ---- */

static void hzc_reset(void) {
    hzc_calls = hzc_admitted = hzc_blocked = hzc_checks = hzc_warnings = hzc_clicks = hzc_held =
            hzc_unreadable = hzc_last_check = hzc_set = 0;
    memset(hzc_index_checks, 0, sizeof(hzc_index_checks));
    memset(hzc_index_clicks, 0, sizeof(hzc_index_clicks));
    memset(hzc_index_tick, 0, sizeof(hzc_index_tick));
    hzc_wrote = 0;
    hzc_failures = 0;
}
/* Before the first admitted frame, on the UI thread, after the player timer. */
static int hzc_arm(void) {
    if (hzc_installed) {
        return stats.active && pt_installed; /* Identical rerun after a loading-UI reload. */
    }
    if (!stats.active || (boot_mode && boot_phase) || stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (!pt_installed) {
        hzc_stage = "timer";
        return 0;
    }
    if (!hzc_pins()) {
        hzc_stage = "pins";
        return 0;
    }
    hzc_reset();
    pt_hazard_after = hzc_after;
    pt_hazard_before = hzc_before;
    hzc_installed = 1;
    hzc_restored = 0;
    hzc_stage = "armed";
    return 1;
}
/* Main-thread tick check; any failure stops the gate with reason 253. */
static int hzc_check(void) {
    if (InterlockedCompareExchange64(&hzc_failures, 0, 0)) {
        return 0;
    }
    const char *why = !pt_installed || pt_hazard_before != hzc_before || pt_hazard_after != hzc_after
                              ? "timer_lost"
                      : !hzc_pins() ? "block_changed"
                                    : NULL;
    if (why) {
        hzc_stage = why;
        InterlockedIncrement64(&hzc_failures);
        return 0;
    }
    return 1;
}
static void hzc_restore(void) {
    if (!hzc_installed) {
        return;
    }
    pt_hazard_before = NULL;
    pt_hazard_after = NULL;
    hzc_installed = 0;
    hzc_restored = 1;
}

/* ---- Status ---- */

static int hzc_status(char *out, size_t capacity) {
    char checks[256], clicks[256];
    status_row checks_list = status_begin(checks, sizeof(checks));
    status_row clicks_list = status_begin(clicks, sizeof(clicks));
    for (unsigned i = 0; i < HZC_INDEXES; i++) {
        status_append_text(&checks_list, i ? "," : "");
        status_append_u64(&checks_list, hzc_index_checks[i]);
        status_append_text(&clicks_list, i ? "," : "");
        status_append_u64(&clicks_list, hzc_index_clicks[i]);
    }
    if (!status_fits(&checks_list) || !status_fits(&clicks_list)) {
        return 0;
    }
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", hzc_installed);
    status_u64(&row, "calls", hzc_calls);
    status_u64(&row, "admitted", hzc_admitted);
    status_u64(&row, "blocked", hzc_blocked);
    status_u64(&row, "checks", hzc_checks);
    status_u64(&row, "warnings", hzc_warnings);
    status_u64(&row, "clicks", hzc_clicks);
    status_u64(&row, "held", hzc_held);
    status_u64(&row, "last_check", hzc_last_check);
    status_hex64(&row, "set", hzc_set);
    status_u64(&row, "unreadable", hzc_unreadable);
    status_text(&row, "by_index", checks);
    status_text(&row, "clicks_by_index", clicks);
    status_uint(&row, "period", hzc_hz());
    status_int(&row, "restored", hzc_restored);
    status_text(&row, "stage", hzc_stage);
    status_i64(&row, "failures", hzc_failures);
    return status_end(&row);
}
