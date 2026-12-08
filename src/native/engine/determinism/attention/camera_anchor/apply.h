/* Camera anchor, part: apply, check and restore. */

/* ---- Apply, check, restore ---- */

static int camfol_fail(const char *why) {
    camfol_stage = why;
    InterlockedIncrement64(&camfol_failures);
    return 0;
}
static int camfol_cas(unsigned char *p, void *const expected[2], void *const value[2]) {
    if ((uintptr_t)p & 15) {
        return 0;
    }
    unsigned __int128 e, v;
    memcpy(&e, expected, 16);
    memcpy(&v, value, 16);
    return __sync_val_compare_and_swap((unsigned __int128 *)p, e, v) == e;
}
/* All four 16-byte blocks from expected to value; on a refused block the ones
 * already written go back. */
static int camfol_local_cas(unsigned char *camera, const float expected[16], const float value[16]) {
    for (unsigned b = 0; b < 4; b++) {
        if (!camoff_cas(camera + CAMFOL_LOCAL + 16u * b, expected + 4 * b, value + 4 * b)) {
            while (b--) {
                camoff_cas(camera + CAMFOL_LOCAL + 16u * b, value + 4 * b, expected + 4 * b);
            }
            return 0;
        }
    }
    return 1;
}
/* One more engine rewrite at tick: refused (storm) past the limit within one window. */
static int camfol_count_reset(uint64_t tick) {
    if (!camfol_window_resets || tick - camfol_window_start >= CAMFOL_RESET_WINDOW) {
        camfol_window_start = tick;
        camfol_window_resets = 0;
    }
    if (camfol_window_resets >= CAMFOL_RESET_LIMIT) {
        return 0;
    }
    ++camfol_window_resets;
    ++camfol_resets;
    camfol_reset_tick = tick;
    camfol_reset_key = 0;
    return 1;
}
/* The anchor pair names two components (vtables in the image) and the mode is 0..6:
 * the engine moved the camera (a reset at a warp, a view change). */
static int camfol_engine_values(const unsigned char *camera, void *const pair[2]) {
    LONG mode = -1;
    if (!read_local(camera + CAMFOL_MODE, &mode, 4) || mode < 0 || mode > 6) {
        return 0;
    }
    for (unsigned i = 0; i < 2; i++) {
        uintptr_t vtable = 0;
        if (!pair[i] || !read_local(pair[i], &vtable, 8) || vtable < (uintptr_t)image ||
            vtable >= (uintptr_t)X4P(X4_RVA_IMAGE_END)) {
            return 0;
        }
    }
    return 1;
}
static int camfol_chase_valid(double back, double up) {
    return isfinite(back) && isfinite(up) && fabs(back) <= CAMFOL_CHASE_LIMIT &&
           fabs(up) <= CAMFOL_CHASE_LIMIT;
}
/* The latched view point of pilot slot `slot` (1-based), checked against its ID; NULL if none. */
static void *camfol_target(unsigned slot) {
    const int at = slot >= 1 && slot <= VIEW_MAX ? view_index_of_slot(slot) : -1;
    if (at < 0) {
        return NULL;
    }
    void *p = x4_component_pointer(view_points[at]);
    uint64_t id = 0;
    if (!p || !read_local((unsigned char *)p + 8, &id, 8) || id != view_ids[at]) {
        return NULL;
    }
    return p;
}
/* Its runtime ID in the list (after camfol_target answered), 0 none. */
static uint64_t camfol_target_id(unsigned slot) {
    const int at = slot >= 1 && slot <= VIEW_MAX ? view_index_of_slot(slot) : -1;
    return at < 0 ? 0 : view_ids[at];
}
/* First call: the pair (and the chase pose) written; later calls check them, take over an engine rewrite,
 * park without a ship, retarget a replaced ship and apply the orbit. */
static int camfol_apply(uint64_t tick, unsigned slot, double back, double up) {
    if (!stats.active || GetCurrentThreadId() != ui_thread) {
        return camfol_fail("guard");
    }
    if (slot < 1 || slot > VIEW_MAX || (camfol_slot && slot != camfol_slot)) {
        return camfol_fail("slot");
    }
    if (!camfol_chase_valid(back, up) || (camfol_calls && (back != camfol_back || up != camfol_up))) {
        return camfol_fail("chase");
    }
    if (!camoff_pins()) {
        return camfol_fail("pins");
    }
    if (camoff_applied) {
        return camfol_fail("camera_offset"); /* both hold the control update */
    }
    unsigned char *camera = camoff_player_camera();
    void *now[2];
    if (!camera || !read_local(camera + CAMFOL_ANCHOR, now, 16)) {
        return camfol_fail("camera");
    }
    camfol_tick = tick;
    ++camfol_calls;
    camfol_slot = slot;
    camfol_back = back;
    camfol_up = up;
    void *target = camfol_target(slot);
    const int chase = back != 0 || up != 0;
    if (!camfol_applied) {
        if (!target) {
            ++camfol_absent;
            camfol_stage = "waiting";
            return 1;
        }
        if (chase) {
            if (!camfol_mode_pin() || !camfol_patch()) {
                return camfol_fail("pins");
            }
            if (((uintptr_t)(camera + CAMFOL_LOCAL) & 15) ||
                !read_local(camera + CAMFOL_LOCAL, camfol_local_original, 64)) {
                return camfol_fail("camera");
            }
            camfol_pose_local(camfol_local_original, camfol_local_written);
            if (!camfol_local_cas(camera, camfol_local_original, camfol_local_written)) {
                return camfol_fail("cas");
            }
        }
        void *value[2] = {target, target};
        if (!camfol_cas(camera + CAMFOL_ANCHOR, now, value)) {
            if (chase) {
                camfol_local_cas(camera, camfol_local_written, camfol_local_original);
            }
            return camfol_fail("cas");
        }
        camfol_chase = chase;
        camfol_local_restored = 0;
        memcpy(camfol_original, now, 16);
        memcpy(camfol_written, value, 16);
        camfol_camera = camera;
        camfol_applied = 1;
        camfol_first = tick;
        unsigned klass;
        camfol_key = world_identity_key(camfol_target_id(slot), &klass);
        camoff_hold(camera);
        camfol_stage = "applied";
        return 1;
    }
    if (camfol_chase && camfol_refill_state() != 1) {
        return camfol_fail("refill_site");
    }
    __declspec(align(16)) float local[16];
    if (camfol_chase && !read_local(camera + CAMFOL_LOCAL, local, 64)) {
        return camfol_fail("camera");
    }
    const int replaced = camera != camfol_camera;
    void *const *expect = camfol_parked ? camfol_original : camfol_written;
    const int pair_moved = replaced || memcmp(now, expect, 16) != 0;
    const int local_moved = camfol_chase && (replaced || memcmp(local, camfol_local_written, 64) != 0);
    if (pair_moved || local_moved) {
        /* The engine moved or replaced the camera: its values are what stop restores; ours go back in. */
        if (!camfol_engine_values(camera, pair_moved ? now : camfol_original)) {
            return camfol_fail(replaced     ? "camera_replaced"
                               : pair_moved ? "overwritten"
                                            : "overwritten_local");
        }
        if (!camfol_count_reset(tick)) {
            return camfol_fail("reset_storm");
        }
        uint64_t id = 0;
        unsigned klass;
        if (pair_moved && read_local((unsigned char *)now[0] + 8, &id, 8) && id) {
            camfol_reset_key = world_identity_key(id, &klass);
        }
        if (replaced) {
            if (!camfol_parked) {
                camfol_cas(camfol_camera + CAMFOL_ANCHOR, camfol_written, camfol_original);
            }
            if (camfol_chase) {
                camfol_local_cas(camfol_camera, camfol_local_written, camfol_local_original);
            }
            camfol_camera = camera;
        }
        if (local_moved) {
            __declspec(align(16)) float written[16];
            camfol_pose_local(local, written);
            if (!camfol_local_cas(camera, local, written)) {
                return camfol_fail("cas");
            }
            memcpy(camfol_local_original, local, 64);
            memcpy(camfol_local_written, written, 64);
        }
        if (pair_moved) {
            memcpy(camfol_original, now, 16);
            if (target) {
                void *value[2] = {target, target};
                if (!camfol_cas(camera + CAMFOL_ANCHOR, now, value)) {
                    return camfol_fail("cas");
                }
                memcpy(camfol_written, value, 16);
                camfol_parked = 0;
            } else if (!camfol_parked) {
                camfol_parked = 1;
                ++camfol_parks;
            }
        }
        camoff_hold(camera);
        camfol_stage = "reset";
        return 1;
    }
    if (!target) {
        /* No ship in the slot: the engine's pair goes back, so the camera never points at a gone ship. */
        ++camfol_absent;
        if (!camfol_parked) {
            if (!camfol_cas(camera + CAMFOL_ANCHOR, camfol_written, camfol_original)) {
                return camfol_fail("cas");
            }
            camfol_parked = 1;
            ++camfol_parks;
        }
        camoff_hold(camera);
        camfol_stage = "parked";
        return 1;
    }
    if (camfol_parked || target != camfol_written[0]) {
        void *value[2] = {target, target};
        if (!camfol_cas(camera + CAMFOL_ANCHOR, camfol_parked ? camfol_original : camfol_written, value)) {
            return camfol_fail("cas");
        }
        memcpy(camfol_written, value, 16);
        ++camfol_retargets;
        unsigned klass;
        camfol_key = world_identity_key(camfol_target_id(slot), &klass);
        camfol_stage = camfol_parked ? "resumed" : "retargeted";
        camfol_parked = 0;
        camoff_hold(camera);
        return 1;
    }
    if (camfol_chase && camfol_orbit_input(tick)) {
        __declspec(align(16)) float written[16];
        camfol_pose_local(camfol_local_written, written);
        if (!camfol_local_cas(camera, camfol_local_written, written)) {
            return camfol_fail("cas");
        }
        memcpy(camfol_local_written, written, 64);
        ++camfol_moves;
    }
    camoff_hold(camera);
    camfol_stage = "kept";
    return 1;
}
static int camfol_check(void) {
    return !InterlockedCompareExchange64(&camfol_failures, 0, 0);
}
static void camfol_restore(void) {
    if (!camfol_applied || camfol_restored) {
        return;
    }
    camfol_unpatch();
    if (camoff_player_camera() != camfol_camera) {
        camfol_stage = "restore_camera";
        return;
    }
    if (camfol_chase && !camfol_local_restored) {
        camfol_local_restored = camfol_local_cas(camfol_camera, camfol_local_written, camfol_local_original);
    }
    /* Parked: the engine's pair is already in place. */
    if (camfol_parked) {
        void *now[2];
        camfol_restored =
                read_local(camfol_camera + CAMFOL_ANCHOR, now, 16) && !memcmp(now, camfol_original, 16);
    } else {
        camfol_restored = camfol_cas(camfol_camera + CAMFOL_ANCHOR, camfol_written, camfol_original);
    }
    if (!camfol_restored) {
        camfol_stage = "restore_foreign";
    }
}
