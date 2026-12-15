/* Render foot, part: arming, the gate's checks, restore, the status row and the trace rows' text. */

/* ---- Arming, the gate's checks, status, rows ---- */

static int rfoot_mode_of(const char *text, size_t length) {
    if (!text) {
        return RFOOT_OFF;
    }
    if (length == 4 && !memcmp(text, "move", 4)) {
        return RFOOT_MOVE;
    }
    if (length == 7 && !memcmp(text, "observe", 7)) {
        return RFOOT_OBSERVE;
    }
    if (length == 6 && !memcmp(text, "follow", 6)) {
        return RFOOT_FOLLOW;
    }
    if (length == 5 && !memcmp(text, "carry", 5)) {
        return RFOOT_CARRY;
    }
    if (length == 5 && !memcmp(text, "cycle", 5)) {
        return RFOOT_CYCLE;
    }
    return RFOOT_OFF;
}
static const char *rfoot_mode_name(int mode) {
    return mode == RFOOT_MOVE      ? "move"
           : mode == RFOOT_CARRY   ? "carry"
           : mode == RFOOT_FOLLOW  ? "follow"
           : mode == RFOOT_OBSERVE ? "observe"
           : mode == RFOOT_CYCLE   ? "cycle"
                                   : "off";
}
/* Stage 3's question (rdisp_claimed, render_display.h): a named figure is this layer's to draw. */
static int rfoot_claims(uint64_t id) {
    if (!id) {
        return 0;
    }
    for (unsigned k = 1; k <= PILOT_SLOTS; k++) {
        if ((uint64_t)InterlockedCompareExchange64(&rfoot_ids[k], 0, 0) == id) {
            return 1;
        }
    }
    return 0;
}
/* gate.render_foot(mode): 'move' or 'follow' after gate.render_motion and gate.render_camera, 'observe' after
 * the render RNG split; before the start, afterwards the same value only. Reads no engine memory: the gate's
 * first tick checks the pins (rfoot_check). */
static int rfoot_arm(int mode, int started) {
    if (mode != RFOOT_MOVE && mode != RFOOT_FOLLOW && mode != RFOOT_CARRY && mode != RFOOT_OBSERVE &&
        mode != RFOOT_CYCLE) {
        return 0;
    }
    if (started) {
        return rfoot_armed && rfoot_mode == mode;
    }
    if ((mode != RFOOT_OBSERVE && (!rdisp_motion_mode || !rdisp_camera_mode)) || rfoot_pins_checked < 0) {
        rfoot_stage = "refused";
        return 0;
    }
    rfoot_mode = mode;
    rfoot_armed = 1;
    rfoot_pending = 1;
    rfoot_pivot = 0;
    rfoot_restored = 1;
    rfoot_stage = "pending";
    rfoot_why = "-";
    rfoot_failures = 0;
    memset(rfoot_items, 0, sizeof(rfoot_items));
    memset(rfoot_floor_room, 0, sizeof(rfoot_floor_room));
    rdisp_walk_on = mode != RFOOT_OBSERVE;
    if (mode != RFOOT_OBSERVE) {
        rdisp_claimed = rfoot_claims;
    }
    InterlockedExchange(&rfoot_active, 0);
    return 1;
}
/* Pivot is optional and follows arming the render mode. A live mode cannot be changed. */
static int rfoot_pivot_arm(int on, int started) {
    if (!on) {
        return 0;
    }
    if (started) {
        return rfoot_pivot;
    }
    if (!rfoot_armed ||
        (rfoot_mode != RFOOT_FOLLOW && rfoot_mode != RFOOT_CARRY && rfoot_mode != RFOOT_CYCLE)) {
        return 0;
    }
    rfoot_pivot = 1;
    rfoot_pivot_frames = rfoot_pivot_held = 0;
    rfoot_pivot_turn_max = 0;
    return 1;
}
/* gate.render_foot_rows(): the per-frame trace, after gate.render_foot. */
static int rfoot_rows_arm(int started) {
    if (!rfoot_armed) {
        return 0;
    }
    if (started) {
        return rfoot_rows_on;
    }
    if (!rfoot_ring) {
        rfoot_ring =
                VirtualAlloc(NULL, sizeof(rfoot_row) * RFOOT_ROWS, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        SESSION_BUFFER(rfoot_ring);
    }
    if (!rfoot_ring) {
        return 0;
    }
    rfoot_rows_on = 1;
    return 1;
}
/* gate.render_foot_figure(slot, id): that slot's stand-in figure (0: none). */
static int rfoot_figure(unsigned slot, uint64_t id) {
    if (!rfoot_armed || slot < 1 || slot > PILOT_SLOTS) {
        return 0;
    }
    InterlockedExchange64(&rfoot_ids[slot], (LONG64)id);
    return 1;
}
static int rfoot_check(void) {
    if (!rfoot_armed) {
        return 1;
    }
    if (rfoot_pending) {
        rfoot_pending = 0;
        if (!image || !rdisp_pins() || !rfoot_pins()) {
            return rfoot_fail("pins");
        }
        rfoot_t0 = rf_qpc();
        rfoot_stage = "armed";
        InterlockedExchange(&rfoot_active, 1);
    }
    return !InterlockedCompareExchange64(&rfoot_failures, 0, 0);
}
static void rfoot_restore(void) {
    InterlockedExchange(&rfoot_active, 0);
    rfoot_pending = 0;
    rdisp_walk_on = 0;
    if (!rfoot_armed) {
        return;
    }
    for (unsigned i = 0; i < 200 && rfoot_open && GetCurrentThreadId() != rfoot_open_thread; i++) {
        Sleep(1);
    }
    rfoot_restored = !rfoot_open && !rfoot_swap_count;
    if (strcmp(rfoot_stage, "failed")) {
        rfoot_stage = "stopped";
    }
}
/* rfoot_status's fields samples= to walk= */
static void rfoot_status_samples(status_row *row) {
    status_u64(row, "samples", rfoot_samples);
    status_u64(row, "sampled", rfoot_sampled);
    status_u64(row, "dead", rfoot_dead);
    status_u64(row, "not_npc", rfoot_not_npc);
    status_u64(row, "no_block", rfoot_no_block);
    status_u64(row, "first", rfoot_first);
    status_u64(row, "moved", rfoot_moved);
    status_u64(row, "still", rfoot_still);
    status_u64(row, "snaps", rfoot_snaps);
    status_u64(row, "reparented", rfoot_reparented);
    status_u64(row, "frames", rfoot_frames);
    status_u64(row, "swapped", rfoot_swapped);
    status_u64(row, "restores", rfoot_restores);
    status_u64(row, "stale", rfoot_stale);
    status_general(row, "disp_m", rfoot_disp_max, 4);
    status_u64(row, "foreign", rfoot_foreign);
    status_u64(row, "nested", rfoot_nested);
    status_i64(row, "failures", rfoot_failures);
    status_int(row, "restored", rfoot_restored);
    status_key(row, "rows");
    status_append_u64(row, rfoot_rows_n);
    status_append_text(row, "/");
    status_append_i64(row, rfoot_row_seq);
    status_key(row, "anim");
    status_append_u64(row, rfoot_anim_reads);
    status_append_text(row, "/");
    status_append_u64(row, rfoot_anim_fail);
    status_key(row, "walk");
    status_append_int(row, rdisp_walk_on);
    status_append_text(row, "/");
    status_append_u64(row, rdisp_walk_frames);
    status_append_text(row, "/");
    status_append_u64(row, rdisp_walk_steps);
}
static int rfoot_status(char *out, size_t capacity) {
    unsigned named = 0, live = 0;
    for (unsigned k = 1; k <= PILOT_SLOTS; k++) {
        named += rfoot_ids[k] != 0;
        live += rfoot_items[k].valid;
    }
    status_row row = status_begin(out, capacity);
    status_text(&row, "mode", rfoot_mode_name(rfoot_mode));
    status_int(&row, "armed", rfoot_armed);
    status_int(&row, "active", rfoot_active);
    status_text(&row, "stage", rfoot_stage);
    status_text(&row, "why", rfoot_why);
    status_uint(&row, "named", named);
    status_uint(&row, "live", live);
    rfoot_status_samples(&row);
    status_key(&row, "follow");
    status_append_u64(&row, rfoot_places);
    status_append_text(&row, "/");
    status_append_u64(&row, rfoot_place_other_room);
    status_append_text(&row, "/");
    status_append_u64(&row, rfoot_place_snaps);
    status_append_text(&row, "/");
    status_append_u64(&row, rfoot_followed);
    status_key(&row, "jump");
    status_append_u64(&row, rfoot_floors);
    status_append_text(&row, "/");
    status_append_u64(&row, rfoot_airborne);
    status_append_text(&row, "/");
    status_append_u64(&row, rfoot_no_floor);
    status_append_text(&row, "/");
    status_append_u64(&row, rfoot_lift_wild);
    status_append_text(&row, "/");
    status_append_u64(&row, rfoot_lifted);
    status_append_text(&row, "/");
    status_append_fixed(&row, rfoot_lift_max * 1000.0, 0);
    status_append_text(&row, "/");
    status_append_u64(&row, rfoot_landings);
    status_u64(&row, "across", rfoot_place_across);
    status_u64(&row, "carry", rfoot_carried);
    status_append_text(&row, "/");
    status_append_fixed(&row, rfoot_carry_max * 1000.0, 0);
    status_u64(&row, "parts", rfoot_part_fixed);
    status_append_text(&row, "/");
    status_append_fixed(&row, rfoot_part_max * 1000.0, 0);
    status_append_text(&row, "/");
    status_append_u64(&row, rfoot_part_tries);
    status_append_text(&row, "/");
    status_append_u64(&row, rfoot_part_far);
    status_text(&row, "pivot", rfoot_pivot ? "on" : "off");
    status_append_text(&row, "/");
    status_append_u64(&row, rfoot_pivot_frames);
    status_append_text(&row, "/");
    status_append_u64(&row, rfoot_pivot_held);
    status_append_text(&row, "/");
    status_append_fixed(&row, rfoot_pivot_turn_max * 1000.0, 0);
    return status_end(&row);
}
/* One person's part of a frame row: p<slot>=id:drawn:local:yaw:zone:player:player yaw:anims, then j<slot>. */
static void rfoot_person_text(status_row *row, const rfoot_row *r, unsigned i) {
    const rfoot_person_row *p = &r->p[i];
    status_key_indexed(row, "p", r->slot[i]);
    status_append_hex_digits(row, p->id, 6);
    status_append_text(row, ":");
    status_append_int(row, p->drawn);
    status_append_text(row, ":");
    if (status_fits(row)) {
        if (p->ok) {
            status_append_fixed(row, p->local[0] * 1000.0f, 0);
            status_append_text(row, ",");
            status_append_fixed(row, p->local[1] * 1000.0f, 0);
            status_append_text(row, ",");
            status_append_fixed(row, p->local[2] * 1000.0f, 0);
            status_append_text(row, ":");
            status_append_fixed(row, p->yaw * 1000.0f, 0);
            status_append_text(row, ":");
            status_append_fixed(row, p->zone[0] * 1000.0f, 0);
            status_append_text(row, ",");
            status_append_fixed(row, p->zone[1] * 1000.0f, 0);
            status_append_text(row, ",");
            status_append_fixed(row, p->zone[2] * 1000.0f, 0);
            status_append_text(row, ":");
        } else {
            status_append_text(row, "-:-:-:");
        }
    }
    if (status_fits(row)) {
        if (p->player_ok) {
            status_append_fixed(row, p->player[0] * 1000.0f, 0);
            status_append_text(row, ",");
            status_append_fixed(row, p->player[1] * 1000.0f, 0);
            status_append_text(row, ",");
            status_append_fixed(row, p->player[2] * 1000.0f, 0);
            status_append_text(row, ":");
            status_append_fixed(row, p->player_yaw * 1000.0f, 0);
            status_append_text(row, ":");
        } else {
            status_append_text(row, "-:-:");
        }
    }
    for (unsigned a = 0; a < p->anims && status_fits(row); a++) {
        if (a) {
            status_append_text(row, ",");
        }
        status_append_hex_digits(row, p->motion[a], 4);
        status_append_text(row, "/");
        status_append_fixed(row, p->elapsed[a] * 10000.0f, 0);
    }
    if (status_fits(row) && p->current < p->anims) {
        status_append_text(row, "*");
        status_append_uint(row, p->current);
    }
    if (status_fits(row) && p->ground >= 0) {
        status_key_indexed(row, "j", r->slot[i]);
        status_append_fixed(row, p->lift * 1000.0f, 0);
        status_append_text(row, ":");
        status_append_int(row, p->ground);
    }
}
/* Row seq (or the oldest still kept) as text; *next = the cursor after it; 0 when there is none yet. Units:
 * mm, mrad, elapsed in 0.1 ms. */
static int rfoot_row_text(uint64_t seq, char *out, size_t capacity, uint64_t *next) {
    const uint64_t total = (uint64_t)InterlockedCompareExchange64(&rfoot_row_seq, 0, 0);
    if (!rfoot_ring || seq >= total) {
        return 0;
    }
    if (total - seq > RFOOT_ROWS) {
        seq = total - RFOOT_ROWS;
    }
    const rfoot_row *r = &rfoot_ring[seq % RFOOT_ROWS];
    if (r->seq != seq) {
        return 0; /* being written */
    }
    status_row row = status_begin(out, capacity);
    status_u64(&row, "seq", r->seq);
    status_u64(&row, "tick", r->tick);
    status_text(&row, "kind", r->kind == 2 ? "mid" : r->kind ? "render" : "step");
    status_i64(&row, "us", r->us);
    status_i64(&row, "pus", r->present_us);
    status_text(&row, "m", rfoot_mode_name(r->mode));
    status_fixed(&row, "s", r->s_world, 4);
    status_fixed(&row, "sc", r->s_camera, 4);
    status_int(&row, "walk", r->walking);
    status_key(&row, "cam");
    status_append_text(&row, r->cam_ok ? "" : "-");
    status_append_fixed(&row, r->cam[0] * 1000.0f, 0);
    status_append_text(&row, ",");
    status_append_fixed(&row, r->cam[1] * 1000.0f, 0);
    status_append_text(&row, ",");
    status_append_fixed(&row, r->cam[2] * 1000.0f, 0);
    status_append_text(&row, ",");
    status_append_fixed(&row, r->fwd[0] * 1000.0f, 0);
    status_append_text(&row, ",");
    status_append_fixed(&row, r->fwd[1] * 1000.0f, 0);
    status_append_text(&row, ",");
    status_append_fixed(&row, r->fwd[2] * 1000.0f, 0);
    for (unsigned i = 0; i < r->people && status_fits(&row); i++) {
        rfoot_person_text(&row, r, i);
    }
    *next = seq + 1;
    return status_end(&row);
}
