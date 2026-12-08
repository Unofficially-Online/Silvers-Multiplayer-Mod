/* Camera anchor, part: the CAMERA_ANCHOR status row. */

/* ---- Status row ---- */

/* stub= is our page's address (differs per run); eye= the bank's camera position from the followed ship. */
static int camfol_status(char *out, size_t capacity) {
    char eye[64] = "-";
    float at[3];
    LONG mode = -1;
    if (camfol_applied && !camfol_restored && camfol_camera) {
        read_local(camfol_camera + CAMFOL_MODE, &mode, 4);
        if (camfol_eye(camfol_camera, camfol_written[0], at)) {
            snprintf(eye, sizeof(eye), "%.1f,%.1f,%.1f", (double)at[0], (double)at[1], (double)at[2]);
        }
    }
    status_row row = status_begin(out, capacity);
    status_u64(&row, "tick", camfol_tick);
    status_u64(&row, "calls", camfol_calls);
    status_u64(&row, "first", camfol_first);
    status_int(&row, "applied", camfol_applied);
    status_uint(&row, "slot", camfol_slot);
    status_hex64(&row, "key", camfol_key);
    status_u64(&row, "retargets", camfol_retargets);
    status_u64(&row, "absent", camfol_absent);
    status_int(&row, "restored", camfol_restored);
    status_text(&row, "stage", camfol_stage);
    status_i64(&row, "failures", camfol_failures);
    status_key(&row, "chase");
    status_append_fixed(&row, camfol_back, 1);
    status_append_text(&row, ",");
    status_append_fixed(&row, camfol_up, 1);
    status_int(&row, "local_restored", camfol_local_restored);
    status_int(&row, "mode", mode);
    status_u64(&row, "refills", camfol_refills);
    status_u64(&row, "refill_skips", camfol_refill_skips);
    status_int(&row, "unpatched", camfol_unpatched);
    status_u64(&row, "resets", camfol_resets);
    status_u64(&row, "reset_tick", camfol_reset_tick);
    status_hex64(&row, "reset_key", camfol_reset_key);
    status_int(&row, "parked", camfol_parked);
    status_u64(&row, "parks", camfol_parks);
    status_int(&row, "orbit", camfol_orbit);
    status_fixed(&row, "yaw", camfol_yaw * 180.0 / 3.14159265358979323846, 1);
    status_fixed(&row, "pitch", camfol_pitch * 180.0 / 3.14159265358979323846, 1);
    status_fixed(&row, "scale", camfol_scale, 2);
    status_u64(&row, "moves", camfol_moves);
    status_key(&row, "input");
    status_append_uint(&row, camfol_input_fg);
    status_append_text(&row, ",");
    status_append_uint(&row, camfol_input_mod);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, camfol_input_mask, 2);
    status_u64(&row, "taps", camfol_taps);
    status_u64(&row, "last_move", camfol_last_move);
    status_hex_u64(&row, "stub", (unsigned long long)(uintptr_t)camfol_stub);
    status_text(&row, "eye", eye);
    return status_end(&row);
}
