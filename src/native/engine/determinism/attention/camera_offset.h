/* Camera offset: a test harness that moves one client's player camera by a fixed offset in metres.
 * It is the camera A/B test of the view point work: does a camera elsewhere change the simulation.
 * The offset is added once to the camera's local position; then its control update is held each tick.
 * Turn on: native_gate_camera_offset = {client = 1 or 2, x, y, z}; off by default (D.EXCLUDED).
 * Limits: fails closed on any rewrite of the camera, stop reason 98; the original goes back at the stop.
 * History: docs/native/history/camera_offset.md */

/* How it works.
 * X4's camera position is its anchor's transform applied to the camera's local position. The first call adds
 * the offset to that local position by compare-and-swap. Every call then marks the camera's control update
 * "not started", so the next frame skips it and the written value holds. Whatever reads the camera through
 * GetOffset sees the moved camera: the simulation, mass traffic and the render. */

/* Entry points (callers in core/gate.c unless named; the lua_* ones in lua/camera_offset_lua.h).
 *   camoff_apply(tick, x, y, z)   lua_camera_offset, every admitted tick (slot 6) on the named client
 *   camoff_check()                gate_tick_body, every gate tick while applied: false stops with 98
 *   camoff_restore()              finish, at the stop: the original local position back
 *   camoff_status(out, size)      lua_camera_offset_status: the CAMERA_OFFSET status row
 *   camoff_pins, camoff_player_camera, camoff_cas, camoff_hold   determinism/attention/camera_anchor.h */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_camera_offset  test only: {client = 1 or 2, x, y, z} metres; off by default
 * Stop reason 98 (core/gate.c) after any failure; the status row's stage says which. */

/* ---- X4's data (9.00 addresses; the build table maps later builds) ---- */

#define CAMOFF_UNIVERSE X4_RVA_UNIVERSE_INSTANCE
#define CAMOFF_CAMERA 0x3d0u
#define CAMOFF_LOCAL X4_OFF_CAMERA_OFFSET
#define CAMOFF_MODE X4_OFF_CAMERA_MODE
/* control update's last-run game time; -1.0 = not started */
#define CAMOFF_HOLD X4_OFF_CAMERA_LAST_UPDATE_GAME_TIME
#define CAMOFF_LIMIT 1.0e7f /* the largest offset per axis, metres */

/* ---- State (written on the UI thread by the apply, and by the restore at the stop) ---- */

static int camoff_verified, camoff_applied, camoff_restored;
static unsigned char *camoff_camera;
static float camoff_delta[3], camoff_original[4], camoff_written[4];
static uint32_t camoff_mode;
static uint64_t camoff_tick, camoff_calls, camoff_first, camoff_holds, camoff_resumed;
static volatile LONG64 camoff_failures; /* read by the gate tick */
static const char *camoff_stage = "idle";

/* ---- Pins ---- */

static int camoff_pins(void) {
    /* Camera::GetOffset to its jump table (anchor, mode, the local PosRot applied), the control update */
    /* through its last-run time test, and the update's time store. */
    if (!camoff_verified) {
        camoff_verified = hash_ok(X4P(0x97a300), 0x3be,
                                  "1f4e10df76e0f90efd7d31a28830dea4a3de889d8787e9cc054f82b24763f068") &&
                          hash_ok(X4P(0x97fe50), 0x136,
                                  "e3fb5fdb0d450f0d67b623159da7858b639e0a602b571f27a8d47f4ffa039cd9") &&
                          hash_ok(X4P(0x9822a0), 0x2c,
                                  "3d026252fca5eca531e51170975db64119417bf7f295ee3e68411f43193aadd3");
    }
    return camoff_verified;
}
/* ---- The player camera (camera_anchor.h uses these too) ---- */

static unsigned char *camoff_player_camera(void) {
    unsigned char *universe = NULL, *camera = NULL;
    return read_local(X4P(CAMOFF_UNIVERSE), &universe, 8) && universe &&
                           read_local(universe + CAMOFF_CAMERA, &camera, 8)
                   ? camera
                   : NULL;
}
/* The local position block by one 16-byte compare-and-swap; 0 when unaligned or changed. */
static int camoff_cas(unsigned char *p, const float expected[4], const float value[4]) {
    if ((uintptr_t)p & 15) {
        return 0;
    }
    unsigned __int128 e, v;
    memcpy(&e, expected, 16);
    memcpy(&v, value, 16);
    return __sync_val_compare_and_swap((unsigned __int128 *)p, e, v) == e;
}
/* Keep the control update in its "not started" state until our next call. */
static void camoff_hold(unsigned char *camera) {
    static const double not_started = -1.0;
    LONG64 bits;
    memcpy(&bits, &not_started, 8);
    if ((uintptr_t)(camera + CAMOFF_HOLD) & 7) {
        return;
    }
    LONG64 prior = InterlockedExchange64((volatile LONG64 *)(camera + CAMOFF_HOLD), bits);
    ++camoff_holds;
    if (prior != bits) {
        ++camoff_resumed; /* the update ran (its skip path stored the time) */
    }
}

/* ---- Apply ---- */

static int camoff_fail(const char *why) {
    camoff_stage = why;
    InterlockedIncrement64(&camoff_failures);
    return 0;
}
static int camoff_valid(double x, double y, double z) {
    return isfinite(x) && isfinite(y) && isfinite(z) && fabs(x) <= CAMOFF_LIMIT && fabs(y) <= CAMOFF_LIMIT &&
           fabs(z) <= CAMOFF_LIMIT && (x != 0 || y != 0 || z != 0);
}
/* The first call moves the camera; later calls check it is unchanged and hold it. */
static int camoff_apply(uint64_t tick, double x, double y, double z) {
    if (!stats.active || GetCurrentThreadId() != ui_thread) {
        return camoff_fail("guard");
    }
    if (!camoff_valid(x, y, z)) {
        return camoff_fail("offset");
    }
    if (!camoff_pins()) {
        return camoff_fail("pins");
    }
    unsigned char *camera = camoff_player_camera();
    float now[4];
    if (!camera || !read_local(camera + CAMOFF_LOCAL, now, 16)) {
        return camoff_fail("camera");
    }
    camoff_tick = tick;
    ++camoff_calls;
    if (!camoff_applied) {
        float value[4];
        memcpy(camoff_original, now, 16);
        memcpy(value, now, 16);
        value[0] += (float)x;
        value[1] += (float)y;
        value[2] += (float)z;
        if (!isfinite(value[0]) || !isfinite(value[1]) || !isfinite(value[2])) {
            return camoff_fail("offset");
        }
        if (!camoff_cas(camera + CAMOFF_LOCAL, now, value)) {
            return camoff_fail("cas");
        }
        camoff_delta[0] = (float)x;
        camoff_delta[1] = (float)y;
        camoff_delta[2] = (float)z;
        memcpy(camoff_written, value, 16);
        camoff_camera = camera;
        camoff_applied = 1;
        camoff_first = tick;
        read_local(camera + CAMOFF_MODE, &camoff_mode, 4);
        camoff_hold(camera);
        camoff_stage = "applied";
        return 1;
    }
    if (camoff_delta[0] != (float)x || camoff_delta[1] != (float)y || camoff_delta[2] != (float)z) {
        return camoff_fail("offset_changed");
    }
    if (camera != camoff_camera) {
        return camoff_fail("camera_replaced");
    }
    if (memcmp(now, camoff_written, 16)) {
        return camoff_fail("overwritten");
    }
    read_local(camera + CAMOFF_MODE, &camoff_mode, 4);
    camoff_hold(camera);
    camoff_stage = "kept";
    return 1;
}

/* ---- Check and restore ---- */

static int camoff_check(void) {
    return !InterlockedCompareExchange64(&camoff_failures, 0, 0);
}
/* By compare-and-swap: a value another writer put there stays. */
static void camoff_restore(void) {
    if (!camoff_applied || camoff_restored) {
        return;
    }
    if (camoff_player_camera() != camoff_camera) {
        camoff_stage = "restore_camera";
        return;
    }
    camoff_restored = camoff_cas(camoff_camera + CAMOFF_LOCAL, camoff_written, camoff_original);
    if (!camoff_restored) {
        camoff_stage = "restore_foreign";
    }
}

/* ---- Status row ---- */

static int camoff_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_u64(&row, "tick", camoff_tick);
    status_u64(&row, "calls", camoff_calls);
    status_u64(&row, "first", camoff_first);
    status_int(&row, "applied", camoff_applied);
    status_uint(&row, "mode", camoff_mode);
    status_key(&row, "delta");
    status_append_fixed(&row, camoff_delta[0], 3);
    status_append_text(&row, ",");
    status_append_fixed(&row, camoff_delta[1], 3);
    status_append_text(&row, ",");
    status_append_fixed(&row, camoff_delta[2], 3);
    status_key(&row, "original");
    status_append_fixed(&row, camoff_original[0], 3);
    status_append_text(&row, ",");
    status_append_fixed(&row, camoff_original[1], 3);
    status_append_text(&row, ",");
    status_append_fixed(&row, camoff_original[2], 3);
    status_key(&row, "written");
    status_append_fixed(&row, camoff_written[0], 3);
    status_append_text(&row, ",");
    status_append_fixed(&row, camoff_written[1], 3);
    status_append_text(&row, ",");
    status_append_fixed(&row, camoff_written[2], 3);
    status_u64(&row, "holds", camoff_holds);
    status_u64(&row, "resumed", camoff_resumed);
    status_int(&row, "restored", camoff_restored);
    status_text(&row, "stage", camoff_stage);
    status_i64(&row, "failures", camoff_failures);
    return status_end(&row);
}
