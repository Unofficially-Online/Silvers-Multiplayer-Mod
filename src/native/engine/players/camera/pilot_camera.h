/* Pilot camera: a client watches its own slot's ship through X4's external target view (prototype).
 * Before pilot_present, a client whose slot ship was not the occupied player ship had no view of it.
 * Use it only in wire runs without pilot_present; pilot_present replaces it and excludes it.
 * Turn on: native_gate_pilot_camera_follow (off; not a session default, in the excluded list).
 * Limits: X4's view switch also posts an MD event, calls view hooks and inserts into a zone tree; those stay.
 * History: docs/native/history/pilot_camera.md */

/* How it works.
 * Each admitted tick the UI thread asks X4 which object the target view shows. When it is not this client's
 * slot ship, it asks X4 to switch, at a limited rate. The switch draws from the thread's random stream and
 * makes runtime IDs: the random word is put back after the call, and the IDs are this client's own. */

/* Entry points (callers in players/camera/lua/pilot_camera_lua.h).
 *   pilot_camera_arm()               gate.pilot_camera_follow(): the probe, before the window
 *   pilot_camera_step(tick)          gate.pilot_camera(tick): the probe, each admitted tick of the window
 *   pilot_camera_status(out, size)   gate.pilot_camera_status(): the probe's PILOT_CAMERA row
 *   pilot_camera_step_using(...)     the testable core of one step, with the X4 calls passed in */

/* Switches and status.
 *   native_gate_pilot_camera_follow   off; excluded from the session defaults, refused with pilot_present
 *   Stop reason: none; a refused or failed switch is a stage of the status row.
 *   Status: pilot_camera_status, one row; tools parse its keys. */

/* ---- X4 functions and limits ---- */

#define PILOT_CAMERA_SET 0x1b9230u
#define PILOT_CAMERA_POSSIBLE 0x1b3750u
#define PILOT_CAMERA_CURRENT 0xafd280u
#define PILOT_CAMERA_WORKER 0x9faad0u
#define PILOT_CAMERA_ID_MAP 0x6cf1500u
#define PILOT_CAMERA_RETRY 60u
#define PILOT_CAMERA_ATTEMPTS 64u
typedef void (*pilot_camera_set_fn)(uint64_t, unsigned char);
typedef unsigned char (*pilot_camera_possible_fn)(uint64_t, unsigned char);
typedef uint64_t (*pilot_camera_current_fn)(void);
typedef struct {
    pilot_camera_set_fn set;
    pilot_camera_possible_fn possible;
    pilot_camera_current_fn current;
} pilot_camera_api;

/* ---- State (UI thread) ---- */

static int pilot_camera_enabled, pilot_camera_checked, pilot_camera_held;
static uint64_t pilot_camera_tick, pilot_camera_last_attempt, pilot_camera_attempts, pilot_camera_applied,
        pilot_camera_hold_ticks, pilot_camera_lost, pilot_camera_refused, pilot_camera_steps,
        pilot_camera_unknown, pilot_camera_ids, pilot_camera_target;
static const char *pilot_camera_stage = "off";

/* ---- Pins ---- */

static int pilot_camera_pins(void) {
    if (!pilot_camera_checked) {
        pilot_camera_checked =
                hash_ok(X4P(PILOT_CAMERA_SET), 56,
                        "0e2bf084c10d06627552f4e24838c733974245484eaa3aea6ed6d313fee3cb39") &&
                                hash_ok(X4P(PILOT_CAMERA_POSSIBLE), 56,
                                        "33ed5545283ccc7429d7af1752b1daf356a7ab5e73d74edec87b16e3b3e3fc73") &&
                                hash_ok(X4P(PILOT_CAMERA_CURRENT), 41,
                                        "1676383ebd57066fefa93ca02e48f3167bbebf4e6cf2c9fb3b1259ef9bb4d4ef") &&
                                hash_ok(X4P(PILOT_CAMERA_WORKER), 1605,
                                        "c6137d093484d23a77c5b22ef4d9345588869a435ac4eece1f14bc2c9c652daf")
                        ? 1
                        : -1;
    }
    return pilot_camera_checked == 1;
}

/* ---- Arming ---- */

/* Before the window: requires the armed prototype; identical reruns succeed. */
static int pilot_camera_arm(void) {
    if (pilot_camera_enabled) {
        return pilot_armed;
    }
    if (!pilot_armed) {
        return 0;
    }
    pilot_camera_enabled = 1;
    pilot_camera_stage = "armed";
    return 1;
}

/* ---- One tick: hold or request the view ---- */

/* One admitted tick on the UI thread. word and inserts are the calling thread's random word and the
 * AutoIDMap's insert counter; NULL when unavailable (no counting). */
static const char *pilot_camera_step_using(const pilot_camera_api *api, uint64_t tick,
                                           volatile uint64_t *word, const volatile uint64_t *inserts) {
    if (!pilot_camera_enabled) {
        return pilot_camera_stage = "off";
    }
    pilot_camera_tick = tick;
    if (!word) {
        return pilot_camera_stage = "thread";
    }
    if (stats.slot < 1 || stats.slot > pilot_slot_count) {
        return pilot_camera_stage = "no_slot";
    }
    pilot_slot *s = &pilot_slots[stats.slot - 1];
    if (!s->resolved || !s->runtime) {
        return pilot_camera_stage = "unresolved";
    }
    if (s->player) {
        return pilot_camera_stage = "own_ship";
    }
    pilot_camera_target = s->saved;
    const uint64_t caller = *word, ids = inserts ? *inserts : 0;
    volatile uint64_t after = caller;
    const char *volatile stage = "held";
    __try {
        if (api->current() == s->runtime) {
            ++pilot_camera_hold_ticks;
            pilot_camera_held = 1;
        } else {
            if (pilot_camera_held) {
                ++pilot_camera_lost;
                pilot_camera_held = 0;
            }
            if (pilot_camera_attempts >= PILOT_CAMERA_ATTEMPTS) {
                stage = "attempts_exhausted";
            } else if (pilot_camera_attempts && tick < pilot_camera_last_attempt + PILOT_CAMERA_RETRY) {
                stage = "waiting";
            } else {
                pilot_camera_last_attempt = tick;
                ++pilot_camera_attempts;
                if (!api->possible(s->runtime, 1)) {
                    ++pilot_camera_refused;
                    stage = "not_possible";
                } else {
                    rid_scope(1);
                    api->set(s->runtime, 1);
                    rid_scope(0); /* its IDs are this client's alone */
                    if (api->current() == s->runtime) {
                        ++pilot_camera_applied;
                        pilot_camera_held = 1;
                        stage = "applied";
                    } else {
                        stage = "not_applied";
                    }
                }
            }
        }
    } __finally {
        DWORD error = GetLastError();
        after = *word;
        *word = caller; /* draws made by the switch never reach the simulation stream */
        rid_scope(0);
        if (AbnormalTermination()) {
            stage = "exception";
        }
        SetLastError(error);
    }
    uint64_t steps = render_rng_distance(caller, after);
    if (steps == UINT64_MAX) {
        ++pilot_camera_unknown;
    } else {
        pilot_camera_steps += steps;
    }
    if (inserts) {
        pilot_camera_ids += *inserts - ids;
    }
    return pilot_camera_stage = stage;
}
static const char *pilot_camera_step(uint64_t tick) {
    pilot_camera_api api;
    memset(&api, 0, sizeof(api));
    if (!pilot_camera_enabled) {
        return pilot_camera_stage = "off";
    }
    if (!stats.active || !accept_ui()) {
        return pilot_camera_stage = "guard";
    }
    if (!pilot_camera_pins()) {
        return pilot_camera_stage = "pins";
    }
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    unsigned char *tls = slots ? (unsigned char *)slots[0] : NULL, *map = NULL;
    uint32_t role = 0;
    if (!tls || !read_local(tls + 0x314, &role, 4) || role != 1) {
        return pilot_camera_step_using(&api, tick, NULL, NULL);
    }
    api.set = (pilot_camera_set_fn)(X4P(PILOT_CAMERA_SET));
    api.possible = (pilot_camera_possible_fn)(X4P(PILOT_CAMERA_POSSIBLE));
    api.current = (pilot_camera_current_fn)(X4P(PILOT_CAMERA_CURRENT));
    if (!read_local(X4P(PILOT_CAMERA_ID_MAP), &map, 8)) {
        map = NULL;
    }
    return pilot_camera_step_using(&api, tick, (volatile uint64_t *)(tls + 0x318),
                                   map ? (const volatile uint64_t *)(map + 0x38) : NULL);
}

/* ---- Status ---- */

static int pilot_camera_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_text(&row, "stage", pilot_camera_stage);
    status_u64(&row, "tick", pilot_camera_tick);
    status_hex64(&row, "target", pilot_camera_target);
    status_int(&row, "held", pilot_camera_held);
    status_u64(&row, "hold_ticks", pilot_camera_hold_ticks);
    status_u64(&row, "attempts", pilot_camera_attempts);
    status_u64(&row, "applied", pilot_camera_applied);
    status_u64(&row, "lost", pilot_camera_lost);
    status_u64(&row, "refused", pilot_camera_refused);
    status_u64(&row, "steps", pilot_camera_steps);
    status_u64(&row, "unknown", pilot_camera_unknown);
    status_u64(&row, "ids", pilot_camera_ids);
    return status_end(&row);
}
