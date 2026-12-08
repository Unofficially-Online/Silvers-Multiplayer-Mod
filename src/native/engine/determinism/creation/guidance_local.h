/* Guidance local: what X4 runs in the simulation for one client's own guidance takes that client's own IDs.
 * Guidance is a client's own choice, so its cues and route searches must not move the shared runtime IDs.
 * The runtime IDs' router asks it about every allocation its site table calls shared.
 * Turn on: native_gate_guidance_local = true, on in every session (Windows); needs the local ID lists.
 * Limits: the MD state of the guidance stays on one client; an unnamed MD frame is counted, never guessed.
 * History: docs/native/history/guidance_local.md */

/* How it works.
 * SetGuidance stays local (presentation/ui/replay/ui_replay.h), and so does what it runs in the simulation.
 * Two rules, read only for a stack the runtime IDs' site table calls shared:
 *   md     an MD frame of the Guidance script (static cue "Guidance.*") is open on the frame thread
 *   route  the stack holds the return address of the guidance route's call of the galaxy route search
 * Only the map and the mission manager's objective route call that function; the AI and the autopilot
 * search routes on their own. */

/* Entry points (included by determinism/creation/runtime_ids.h, Windows only).
 *   glocal_arm()                lua_guidance_local (lua/guidance_local_lua.h), right after rid_local_arm
 *   glocal_route_of(frames, n)  rid_route_of: every allocation on a shared route, on the allocating thread
 *   glocal_frame()              rid_frame: every gate boundary, the frames still the script RNG's
 *   glocal_status(out, size)    lua_guidance_local_status: the GUIDANCE_LOCAL status row */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_guidance_local  true (default); needs native_gate_runtime_ids_local, native_gate_script_rng
 *                               with its MD bit and native_gate_md_timed_rng, else the arm refuses
 * A failure stops with the runtime IDs' reason 130 (stages guidance_*). */

/* ---- X4's code (9.00 addresses; the build table maps later builds) ---- */

#define GLOCAL_ROUTE_FN 0xa32f80u      /* the map's and the mission manager's guidance route */
#define GLOCAL_ROUTE_SIZE 0x68u
#define GLOCAL_ROUTE_CALL 0xa32fdeu    /* E8 -> the galaxy route search */
#define GLOCAL_ROUTE_RET 0xa32fe3u     /* its return address: what the route rule looks for in a stack */
#define GLOCAL_ROUTE_SEARCH 0x5c97e0u
#define GLOCAL_ROUTE_SHA "7ef4f74e074b8fe9fb28f891c48ef7c7bdb1f02628109bd2adada0d72920288b"
#define GLOCAL_CALLERS 5u
static const uint32_t glocal_callers[GLOCAL_CALLERS] = {0xde4834u, 0xde486fu, 0xde48b1u, 0x1148cbau,
                                                        0x1148d21u};
static const char glocal_module[] = "Guidance.";  /* the encoded "module." prefix of a static cue's name */

/* ---- State ---- */

/* What the rules answer. */
enum {
    GLOCAL_NONE = 0,
    GLOCAL_MD = 1,
    GLOCAL_ROUTE = 2
};
/* on: set by the arm (UI thread), cleared at a failed boundary (main thread).
 * The counters: any allocating thread. */
static volatile LONG glocal_on;
static int glocal_armed;
static const char *glocal_stage = "off";
static volatile LONG64 glocal_md, glocal_route, glocal_unnamed;

/* ---- Pins ---- */

/* An E8 at site that calls target. */
static int glocal_calls(uint32_t site, uint32_t target) {
    int32_t rel;
    memcpy(&rel, X4P(site) + 1u, 4);
    return X4P(site)[0] == 0xe8 && X4REL(site + 5u, rel) == target;
}
static int glocal_pins(void) {
    if (!hash_ok(X4P(GLOCAL_ROUTE_FN), GLOCAL_ROUTE_SIZE, GLOCAL_ROUTE_SHA) ||
        !glocal_calls(GLOCAL_ROUTE_CALL, GLOCAL_ROUTE_SEARCH) || GLOCAL_ROUTE_CALL + 5u != GLOCAL_ROUTE_RET) {
        return 0;
    }
    for (unsigned i = 0; i < GLOCAL_CALLERS; i++) {
        if (!glocal_calls(glocal_callers[i], GLOCAL_ROUTE_FN)) {
            return 0;
        }
    }
    return 1;
}

/* ---- The two rules ---- */

/* A scope whose static cue belongs to the Guidance script. */
static int glocal_named(const script_rng_frame *f) {
    return f->id.kind == SCRIPT_RNG_MD && !strncmp(f->id.name, glocal_module, sizeof(glocal_module) - 1u);
}
/* rid_route_of, a stack the table calls shared: GLOCAL_MD, GLOCAL_ROUTE or GLOCAL_NONE. */
static unsigned glocal_route_of(const uint32_t *frames, unsigned count) {
    if (!InterlockedCompareExchange(&glocal_on, 0, 0)) {
        return GLOCAL_NONE;
    }
    for (unsigned i = 0; i < count; i++) {
        if (frames[i] == GLOCAL_ROUTE_RET) {
            InterlockedIncrement64(&glocal_route);
            return GLOCAL_ROUTE;
        }
    }
    if (GetCurrentThreadId() != ui_thread) {
        return GLOCAL_NONE;
    }
    int unnamed = 0;
    for (const script_rng_frame *f = script_rng_current; f; f = f->parent) {
        if (glocal_named(f)) {
            InterlockedIncrement64(&glocal_md);
            return GLOCAL_MD;
        }
        /* A frame of the same cue as its owner carries no name of its own; any other MD frame should. */
        if (f->id.kind == SCRIPT_RNG_MD && !f->id.name[0] && f->state != SR_SAME) {
            unnamed = 1;
        }
    }
    if (unnamed) {
        InterlockedIncrement64(&glocal_unnamed);
    }
    return GLOCAL_NONE;
}

/* ---- Arm and boundary check ---- */

/* Right after rid_local_arm, before the load (UI thread). A rerun after a loading-UI reload is accepted. */
static int glocal_arm(void) {
    if (glocal_armed) {
        return InterlockedCompareExchange(&glocal_on, 0, 0) != 0;
    }
    if (!stats.active || rid_mode != RID_SET || rid_sealed || GetCurrentThreadId() != ui_thread) {
        glocal_stage = "guidance_phase";
        return 0;
    }
    if (!InterlockedCompareExchange(&rid_local_on, 0, 0)) {
        glocal_stage = "guidance_lists";
        return 0;
    }
    if (!script_rng_armed || !(script_rng_mask & SCRIPT_RNG_MD) || !script_rng_cue_installed ||
        !md_timed_armed || md_timed_sites_installed() != MD_TIMED_SITES) {
        glocal_stage = "guidance_frames";
        return 0;
    }
    if (!glocal_pins()) {
        glocal_stage = "guidance_pins";
        return 0;
    }
    glocal_armed = 1;
    glocal_stage = "armed";
    InterlockedExchange(&glocal_on, 1);
    return 1;
}
/* Every gate boundary: the frames the md rule reads are still the script RNG's. */
static int glocal_frame(void) {
    if (!InterlockedCompareExchange(&glocal_on, 0, 0)) {
        return 1;
    }
    if (InterlockedCompareExchange(&script_rng_active, 0, 0) && script_rng_owned() && md_timed_owned()) {
        return 1;
    }
    glocal_stage = "guidance_frames";
    InterlockedExchange(&glocal_on, 0);
    return 0;
}

/* ---- Status row ---- */

static int glocal_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", glocal_armed);
    status_int(&row, "on", (int)InterlockedCompareExchange(&glocal_on, 0, 0));
    status_text(&row, "stage", glocal_stage);
    status_i64(&row, "md", glocal_md);
    status_i64(&row, "route", glocal_route);
    status_i64(&row, "unnamed", glocal_unnamed);
    status_key(&row, "module");
    /* at most the module buffer's length less two: the text may fill it to the last byte */
    status_append_format(&row, "%.*s", (int)(sizeof(glocal_module) - 2u), glocal_module);
    return status_end(&row);
}
