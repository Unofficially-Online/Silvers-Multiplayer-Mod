/* Camera perturb: a test harness that changes one client's field of view every admitted step.
 * It shows whether what one camera draws leaks into the simulation (the render parity-leak test).
 * Only the player camera's field of view changes, in memory: the base value times 1, 0.7, 0.4, 0.7 by tick.
 * Turn on: native_gate_camera_perturb = 1 or 2, the slot that perturbs; off by default (D.EXCLUDED).
 * Limits: fails closed when another writer changed the value; the original is put back at the stop.
 * History: docs/native/history/camera_perturb.md */

/* Entry points (callers in core/gate.c; the lua_* ones in lua/camera_perturb_lua.h).
 *   camera_perturb_apply(tick)          lua_camera_perturb, every admitted tick on the perturbing client
 *   camera_perturb_restore()            finish, at the stop: the original field of view back
 *   camera_perturb_status(out, size)    lua_camera_perturb_status: the CAMERA_PERTURB status row */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_camera_perturb  test only: the slot (1 or 2) whose camera is perturbed; off by default
 * No stop reason; the status row's stage says why a step was skipped. */

/* ---- X4's data (9.00 addresses; the build table maps later builds) ---- */

#define CAMERA_UNIVERSE 0x3d198f8u
#define CAMERA_PLAYER 0x3d0u
#define CAMERA_FOV 0x85cu
#define CAMERA_MODE 0x868u

/* ---- State (written on the UI thread by the apply, and by the restore at the stop) ---- */

static const float camera_perturb_factors[4] = {1.0f, 0.7f, 0.4f, 0.7f};
static int camera_perturb_verified, camera_perturb_saved, camera_perturb_restored;
static unsigned char *camera_perturb_camera;
static uint32_t camera_perturb_original, camera_perturb_written; /* float bits */
static uint64_t camera_perturb_calls, camera_perturb_skipped, camera_perturb_tick, camera_perturb_failures;
static const char *camera_perturb_stage = "idle";

/* ---- Pins ---- */

static int camera_perturb_pins(void) {
    /* Lua::SetFOVOption: g_Universe+0x3d0 player camera, mode +0x868, FOV +0x85c. */
    if (!camera_perturb_verified) {
        camera_perturb_verified = hash_ok(X4P(0x2a8515), 0x97,
                                          "cd4b345f7b749277f93056a7534e49dd45aa567aec0d6880bbd62e8d422f0ffd");
    }
    return camera_perturb_verified;
}

/* ---- The player camera ---- */

static unsigned char *camera_perturb_player(void) {
    unsigned char *universe = NULL, *camera = NULL;
    return read_local(X4P(CAMERA_UNIVERSE), &universe, 8) && universe &&
                           read_local(universe + CAMERA_PLAYER, &camera, 8)
                   ? camera
                   : NULL;
}

/* ---- Apply ---- */

static int camera_perturb_fail(const char *why) {
    camera_perturb_stage = why;
    ++camera_perturb_failures;
    return 0;
}
static int camera_perturb_apply(uint64_t tick) {
    if (!stats.active || GetCurrentThreadId() != ui_thread) {
        return camera_perturb_fail("guard");
    }
    if (!camera_perturb_pins()) {
        return camera_perturb_fail("pins");
    }
    unsigned char *camera = camera_perturb_player();
    uint32_t now, mode;
    float base, value;
    if (!camera || !read_local(camera + CAMERA_FOV, &now, 4) || !read_local(camera + CAMERA_MODE, &mode, 4)) {
        return camera_perturb_fail("camera");
    }
    if (!camera_perturb_saved) {
        camera_perturb_camera = camera;
        camera_perturb_original = camera_perturb_written = now;
        camera_perturb_saved = 1;
    } else if (camera != camera_perturb_camera) {
        return camera_perturb_fail("camera_replaced");
    } else if (now != camera_perturb_written) {
        return camera_perturb_fail("fov_changed");
    }
    camera_perturb_tick = tick;
    /* The field of view is not live in this camera mode. */
    if (mode > 2 && mode != 4) {
        ++camera_perturb_skipped;
        camera_perturb_stage = "mode";
        return 1;
    }
    memcpy(&base, &camera_perturb_original, 4);
    if (!isfinite(base) || base <= 0.0f || base > 4.0f) {
        return camera_perturb_fail("fov_range");
    }
    value = base * camera_perturb_factors[tick % 4];
    memcpy(&camera_perturb_written, &value, 4);
    InterlockedExchange((volatile LONG *)(camera + CAMERA_FOV), (LONG)camera_perturb_written);
    ++camera_perturb_calls;
    camera_perturb_stage = "applied";
    return 1;
}

/* ---- Restore ---- */

/* By compare-and-swap: a value another writer put there stays. */
static void camera_perturb_restore(void) {
    if (!camera_perturb_saved || camera_perturb_restored) {
        return;
    }
    unsigned char *camera = camera_perturb_player();
    if (camera != camera_perturb_camera) {
        camera_perturb_stage = "restore_camera";
        return;
    }
    camera_perturb_restored = (uint32_t)InterlockedCompareExchange(
                                      (volatile LONG *)(camera + CAMERA_FOV), (LONG)camera_perturb_original,
                                      (LONG)camera_perturb_written) == camera_perturb_written;
    if (!camera_perturb_restored) {
        camera_perturb_stage = "restore_foreign";
    }
}

/* ---- Status row ---- */

static int camera_perturb_status(char *out, size_t capacity) {
    float original, written;
    memcpy(&original, &camera_perturb_original, 4);
    memcpy(&written, &camera_perturb_written, 4);
    status_row row = status_begin(out, capacity);
    status_u64(&row, "tick", camera_perturb_tick);
    status_u64(&row, "calls", camera_perturb_calls);
    status_u64(&row, "skipped", camera_perturb_skipped);
    status_fixed(&row, "factor", camera_perturb_factors[camera_perturb_tick % 4], 2);
    status_fixed(&row, "original", (double)original, 6);
    status_fixed(&row, "written", (double)written, 6);
    status_int(&row, "restored", camera_perturb_restored);
    status_text(&row, "stage", camera_perturb_stage);
    status_u64(&row, "failures", camera_perturb_failures);
    return status_end(&row);
}
