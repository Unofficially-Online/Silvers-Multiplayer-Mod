/* Mass traffic, part: the player camera's state as the passes read it, and the MASS_TRAFFIC and
 * REGION_PASS status rows. */

/* The player camera's control state as the passes read it next: its mode and a hash of its local pose,
 * which the control update rewrites every frame. 0 when there is no camera. */
static uint64_t mt_camera_hash(uint32_t *mode) {
    unsigned char *universe = NULL, *camera = NULL, local[0x40];
    *mode = UINT32_MAX;
    if (!read_local(X4P(X4_RVA_UNIVERSE_INSTANCE), &universe, 8) || !universe ||
        !read_local(universe + 0x3d0, &camera, 8) || !camera ||
        !read_local(camera + 0x590, local, sizeof(local)) || !read_local(camera + 0x868, mode, 4)) {
        return 0;
    }
    uint64_t h = 0xcbf29ce484222325ULL;
    for (unsigned i = 0; i < sizeof(local); i++) {
        h ^= local[i];
        h *= 0x100000001b3ULL;
    }
    return h;
}
static const char *mt_mode_name(int mode) {
    return mode == MT_SYNC ? "sync" : mode == MT_OBSERVE ? "observe" : "off";
}
/* The pass part of a status line: joins, waits, the thread's word and draws, the longest stall. */
static int mt_pass_text(const mt_pass *p, char *out, size_t capacity) {
    char stall[160];
    int k = snprintf(stall, sizeof(stall), "%llu:%llu:%08x", (unsigned long long)p->stall_tick,
                     (unsigned long long)p->stall_ms, p->stall_rip);
    for (unsigned i = 0; i < p->stall_depth && i < MT_STALL_FRAMES && k > 0 && (size_t)k < sizeof(stall);
         i++) {
        k += snprintf(stall + k, sizeof(stall) - (size_t)k, "%c%x", i ? ',' : ':', p->stall_stack[i]);
    }
    status_row row = status_begin(out, capacity);
    status_u64(&row, "joins", p->joins);
    status_u64(&row, "busy", p->busy);
    status_u64(&row, "unknown", p->unknown);
    status_u64(&row, "absent", p->absent);
    status_u64(&row, "wait_us", p->wait_us);
    status_u64(&row, "max_wait_us", p->max_wait_us);
    status_u64(&row, "total_wait_us", p->total_wait_us);
    status_hex64(&row, "word", p->word);
    status_u64(&row, "draws", p->draws);
    status_u64(&row, "total_draws", p->total_draws);
    status_u64(&row, "draws_unknown", p->draws_unknown);
    status_u64(&row, "seeds", p->seeds);
    status_u64(&row, "stalls", p->stalls);
    status_text(&row, "stall", p->stalls ? stall : "-");
    return status_end(&row);
}
static int mt_status(char *out, size_t capacity) {
    uint32_t camera_mode;
    uint64_t camera = mt_camera_hash(&camera_mode);
    char camera_text[40], pass[512];
    if (camera) {
        snprintf(camera_text, sizeof(camera_text), "%u:%016llx", camera_mode, (unsigned long long)camera);
    } else {
        strcpy(camera_text, "-");
    }
    if (!mt_pass_text(&mt_traffic, pass, sizeof(pass))) {
        return 0;
    }
    /* the row ends with players/player_gone.h's stage and its calls passed and skipped */
    status_row row = status_begin(out, capacity);
    status_text(&row, "mode", mt_mode_name(mt_traffic.mode));
    status_int(&row, "armed", mt_active);
    status_int(&row, "installed", mt_installed);
    status_u64(&row, "frame", mt_frame == UINT64_MAX ? 0 : mt_frame);
    status_i64(&row, "tries", mt_frame_try);
    status_i64(&row, "skips", mt_frame_failed);
    status_i64(&row, "total_tries", mt_try_total);
    status_i64(&row, "total_skips", mt_try_failed);
    status_u64(&row, "first_skip", mt_first_skip);
    status_separate(&row);
    status_append_text(&row, pass);
    status_key(&row, "worker");
    status_append_i64(&row, mt_worker_waits);
    status_append_text(&row, "/");
    status_append_i64(&row, mt_worker_wakes);
    status_text(&row, "camera", camera_text);
    status_int(&row, "restored", mt_restored);
    status_text(&row, "stage", mt_stage);
    status_i64(&row, "failures", mt_failures);
    status_uint(&row, "stride", mt_stride_now());
    status_u64(&row, "stride_skips", mt_stride_skips);
    status_u64(&row, "teardown_gives", mt_teardown_gives);
    status_int(&row, "quit_site", mt_quit_done);
    status_u64(&row, "quit_waits", mt_quit_waits);
    status_u64(&row, "quit_gives", mt_quit_gives);
    status_key(&row, "player_gone");
    status_append_text(&row, pgone_stage);
    status_append_text(&row, "/");
    status_append_i64(&row, pgone_passed);
    status_append_text(&row, "/");
    status_append_i64(&row, pgone_skipped);
    if (mt_nowait) { /* X4MP_TRAFFIC_NOWAIT only: the row is unchanged without it */
        status_uint(&row, "nowait", mt_nowait);
        status_key(&row, "late");
        status_append_u64(&row, mt_late_defers);
        status_append_text(&row, "/");
        status_append_u64(&row, mt_late_joins);
        status_append_text(&row, "/");
        status_append_u64(&row, mt_late_bad);
        status_int(&row, "pending", mt_late_pending());
    }
    return status_end(&row);
}
static int mt_region_status(char *out, size_t capacity) {
    uint32_t camera_mode;
    uint64_t camera = mt_camera_hash(&camera_mode);
    char camera_text[40], pass[512];
    if (camera) {
        snprintf(camera_text, sizeof(camera_text), "%u:%016llx", camera_mode, (unsigned long long)camera);
    } else {
        strcpy(camera_text, "-");
    }
    if (!mt_pass_text(&mt_region, pass, sizeof(pass))) {
        return 0;
    }
    status_row row = status_begin(out, capacity);
    status_text(&row, "mode", mt_mode_name(mt_region.mode));
    status_int(&row, "armed", mt_active);
    status_int(&row, "installed", mt_installed);
    status_separate(&row);
    status_append_text(&row, pass);
    status_key(&row, "worker");
    status_append_i64(&row, mt_worker_waits);
    status_append_text(&row, "/");
    status_append_i64(&row, mt_worker_wakes);
    status_text(&row, "camera", camera_text);
    status_int(&row, "restored", mt_restored);
    status_text(&row, "stage", mt_stage);
    status_i64(&row, "failures", mt_failures);
    status_int(&row, "pose_site", mt_pose_done);
    status_key(&row, "pose");
    status_append_i64(&row, mt_pose_latches);
    status_append_text(&row, "/");
    status_append_i64(&row, mt_pose_skips);
    status_append_text(&row, "/");
    status_append_i64(&row, mt_pose_hits);
    status_append_text(&row, "/");
    status_append_i64(&row, mt_pose_composed);
    status_append_text(&row, "/");
    status_append_i64(&row, /* latches/skips/hits/composed */
                      (long long)mt_pose_native);
    status_append_text(&row, "/");
    status_append_i64(&row, mt_pose_other_time);
    status_append_text(&row, "/");
    status_append_i64(&row, mt_pose_stale);
    status_text(&row, "start", /* /native/other_time/stale */
                mt_region_own ? "join" : "frame");
    status_u64(&row, "starts", mt_region_starts);
    status_u64(&row, "started_outside", mt_region_outside);
    status_u64(&row, "outside_tick", mt_region_outside_tick);
    return status_end(&row);
}
