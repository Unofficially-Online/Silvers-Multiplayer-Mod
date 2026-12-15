/* Own predict, part: the display pose other modules read, the HUD's offset, and slot 10's present
 * mode. */

/* ---- The display pose and the HUD's offset ---- */

/* The displayed pose of a predicted slot at a display offset (steps from this tick, -1..1): the
 * shown pose moved at its last rates, the correction decayed by the offset. 0 without one. */
static int opred_display_pose_of(unsigned slot, double offset, float out[12], uint64_t tick, double limit) {
    if (!opred_armed || slot < 1 || slot > pilot_slot_count) {
        return 0;
    }
    const opred_slot *p = &opred_slots[slot - 1];
    if (!p->enabled || !p->ready || p->display_tick != tick) {
        return 0;
    }
    if (!isfinite(offset) || offset == 0.0) {
        memcpy(out, p->shown, sizeof(p->shown));
        return 1;
    }
    if (offset < -1.0) {
        offset = -1.0;
    }
    if (offset > limit) {
        offset = limit;
    }
    predict_pose moved = p->end, display;
    predict_offset c = p->correction;
    predict_advance(&moved, p->end_rates, offset * PREDICT_DT);
    double lambda = opred_tau_ms ? exp(-1000.0 * offset * PREDICT_DT / (double)opred_tau_ms)
                                 : (offset > 0 ? 0.0 : 1.0);
    for (unsigned i = 0; i < 3; i++) {
        c.p[i] *= lambda;
        c.r[i] *= lambda;
        if (offset < 0) {
            c.p[i] -= offset * p->band.p[i];
            c.r[i] -= offset * p->band.r[i];
        }
    }
    predict_offset_apply(&moved, &c, &display);
    predict_floats(&display, out);
    return 1;
}
static int opred_display_pose(unsigned slot, double offset, float out[12]) {
    return opred_display_pose_of(slot, offset, out, stats.issued, 1.0);
}
/* The display offsets slot 10 drew with during the last step (the step frame's and each render-only frame's),
 * as their mean: where the HUD's projections aim (presentation/ui/own_predict_hud.h). Slot 6 runs once per
 * step, slot 10 once per frame, and the offsets are not around 0: with native_gate_render_motion =
 * 'interpolate' (the play default) every frame draws step N-1 advanced, so the step frame is at -1 and a
 * render-only frame at about -0.5 (rdisp_sample). Markers placed for offset 0 were then a whole step of
 * camera motion ahead of the step frame's picture (hud4: the mean read 0 because only 0..1 was counted; the
 * user: better, still lagging). Placed for the mean they are off by half the spread at most. */
static uint64_t opred_offset_tick;
static double opred_offset_sum, opred_offset_mean;
static unsigned opred_offset_count;
static void opred_offset_note(double offset) {
    if (opred_offset_tick != stats.issued) {
        if (opred_offset_count) {
            opred_offset_mean =
                    0.5 * opred_offset_mean + 0.5 * (opred_offset_sum / (double)opred_offset_count);
        }
        opred_offset_tick = stats.issued;
        opred_offset_sum = 0.0;
        opred_offset_count = 0;
    }
    if (isfinite(offset) && offset >= -1.0 && offset <= 1.0) {
        opred_offset_sum += offset;
        ++opred_offset_count;
    }
}
static double opred_hud_offset(void) {
    const double mean = opred_offset_mean;
    return !isfinite(mean) ? 0.0 : mean < -1.0 ? -1.0 : mean > 1.0 ? 1.0 : mean;
}

/* ---- Slot 10: present mode, on the MoveWorker inside the render RNG split's wrapper ---- */

static __attribute__((unused)) int opred_owns(const void *object) {
    for (unsigned i = 0; opred_open && i < PILOT_SLOTS; i++) {
        if (opred_open_at[i] && opred_open_object[i] == object) {
            return 1;
        }
    }
    return 0;
}
/* hud = 0: slot 10's draw. hud = 1: the UI's projections in slot 6 (presentation/ui/own_predict_hud.h): the
 * same swap at offset 0, and before this tick's opred_frame has run (the start of slot 6) the pose is the
 * previous tick's display advanced by one step at its last rates (provisional: the block then holds this
 * tick's simulated pose, which the predictor has not sampled yet, so there is nothing to compare it with; the
 * pointer swap and its restore are checked as ever). */
static uint64_t opred_hud_exact, opred_hud_provisional, opred_hud_stale, opred_hud_refused;
static int opred_present_enter_as(int hud) {
    if (!opred_armed || (opred_mode != OPRED_PRESENT && opred_mode != OPRED_SWAP) || !stats.active) {
        return 0;
    }
    if (join_catching_up()) {
        ++opred_present_catchup;
        return 0;
    } /* a joiner before its handover draws the plain steps */
    if (!hud) {
        ++opred_present_calls;
    }
    if (opred_open) {
        InterlockedIncrement64(&opred_failures);
        opred_stage = hud ? "hud_nested" : "present_nested";
        return 0;
    }
    if (GetCurrentThreadId() != ui_thread) {
        ++opred_present_thread;
        return 0;
    }
    double offset = hud ? opred_hud_offset() : opred_display_offset ? opred_display_offset() : 0.0;
    if (!hud) {
        opred_offset_note(offset);
    }
    unsigned opened = 0;
    for (unsigned i = 0; i < pilot_slot_count && i < PILOT_SLOTS; i++) {
        opred_slot *p = &opred_slots[i];
        const pilot_slot *s = &pilot_slots[i];
        opred_open_at[i] = NULL;
        if (!p->enabled || !p->ready || !p->object) {
            continue;
        }
        const int provisional = hud && stats.issued && p->display_tick + 1 == stats.issued;
        if ((p->display_tick != stats.issued && !provisional) || s->object != p->object) {
            ++*(hud ? &opred_hud_stale : &opred_present_stale);
            continue;
        }
        unsigned char *parent = NULL, *block = NULL, *volatile *at = NULL;
        float now[16];
        if (!opred_view(p->object, &parent, &at, &block, now) || parent != p->parent) {
            ++*(hud ? &opred_hud_refused : &opred_present_refused);
            continue;
        }
        if (!provisional && !opred_same(now, p->sim_floats)) {
            if (hud || !p->prev_valid || !opred_same(now, p->prev_floats)) {
                ++*(hud ? &opred_hud_refused : &opred_present_refused);
                continue;
            }
            ++opred_present_previous; /* a render-only frame on the other bank */
        }
        float *mine = opred_blocks[i], shown[12];
        if (!read_local(block, mine, OPRED_BLOCK_BYTES)) {
            if (!read_local(block, mine, OPRED_BLOCK_MIN)) {
                ++opred_present_refused;
                continue;
            }
            memset(mine + OPRED_BLOCK_MIN / 4, 0, sizeof(opred_blocks[i]) - OPRED_BLOCK_MIN);
        }
        if (opred_mode == OPRED_SWAP) {
            for (unsigned r = 0; r < 4; r++) {
                memcpy(shown + 3 * r, now + 4 * r, 3 * sizeof(float)); /* the block's own pose */
            }
        } else if (provisional ? !opred_display_pose_of(i + 1, 1.0 + offset, shown, stats.issued - 1, 2.0)
                               : !opred_display_pose(i + 1, offset, shown)) {
            ++*(hud ? &opred_hud_stale : &opred_present_stale);
            continue;
        }
        for (unsigned r = 0; r < 4; r++) {
            memcpy(mine + 4 * r, shown + 3 * r, 3 * sizeof(float)); /* w lanes stay the engine's */
        }
        if (!hud &&
            p->own) { /* the drawn step since the previous frame (a choppy view: frames standing still at speed) */
            const double step = sqrt(predict_dot3(p->end_rates, p->end_rates)) * PREDICT_DT;
            if (p->frame_parent == p->parent) {
                double d[3];
                for (unsigned c = 0; c < 3; c++) {
                    d[c] = (double)shown[c] - p->frame_last[c];
                }
                const double moved = sqrt(predict_dot3(d, d));
                if (isfinite(moved)) {
                    ++p->frame_n;
                    p->frame_sum += moved;
                    if (moved > p->frame_max) {
                        p->frame_max = moved;
                    }
                    if (step > OPRED_SPEED_RESUME * PREDICT_DT && moved < 0.05 * step) {
                        ++p->frame_still; /* at travel and highway speeds */
                    }
                }
            }
            double rot[9];
            for (unsigned c = 0; c < 9; c++) {
                rot[c] = (double)shown[3 + c];
            }
            if (p->frame_parent == p->parent && p->frame_rot_valid) {
                const double turn = predict_angle(p->frame_rot, rot);
                if (isfinite(turn) && p->frame_rot_valid > 1 && turn > 1e-3 && p->frame_turn > 1e-3) {
                    const double jerk = fabs(turn - p->frame_turn);
                    ++p->frame_jerk_n;
                    p->frame_jerk_sq += jerk * jerk;
                    if (jerk > p->frame_jerk_max) {
                        p->frame_jerk_max = jerk;
                    }
                }
                p->frame_turn = isfinite(turn) ? turn : 0.0;
                p->frame_rot_valid = 2;
            } else {
                p->frame_rot_valid = 1;
            }
            memcpy(p->frame_rot, rot, sizeof(rot));
            for (unsigned c = 0; c < 3; c++) {
                p->frame_last[c] = shown[c];
            }
            p->frame_parent = p->parent;
        }
        int swapped = 0;
        __try {
            swapped = InterlockedCompareExchangePointer((void *volatile *)at, (void *)mine, (void *)block) ==
                      (void *)block;
        } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                     : EXCEPTION_CONTINUE_SEARCH) {
            swapped = 0;
        }
        if (!swapped) {
            ++opred_present_refused;
            continue;
        }
        opred_open_at[i] = at;
        opred_open_saved[i] = block;
        opred_open_object[i] = p->object;
        ++opened;
        if (!hud) {
            ++opred_present_applied;
        } else if (provisional) {
            ++opred_hud_provisional;
        } else {
            ++opred_hud_exact;
        }
    }
    opred_open = opened != 0;
    return opred_open;
}
static int opred_present_enter(void) {
    return opred_present_enter_as(0);
}
/* After the original (also on unwind): every swapped entry back unless the engine replaced it. */
static void opred_present_leave(int entered) {
    if (!entered) {
        return;
    }
    for (unsigned i = PILOT_SLOTS; i-- > 0;) {
        unsigned char *volatile *at = opred_open_at[i];
        if (!at) {
            continue;
        }
        int back = -1;
        __try {
            back = InterlockedCompareExchangePointer((void *volatile *)at, (void *)opred_open_saved[i],
                                                     (void *)opred_blocks[i]) == (void *)opred_blocks[i];
        } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                     : EXCEPTION_CONTINUE_SEARCH) {
            back = -1;
        }
        if (back == 1) {
            ++opred_present_restored;
        } else if (back == 0) {
            ++opred_present_lost; /* the engine's own pointer stands */
        } else {
            InterlockedIncrement64(&opred_failures);
            opred_stage = "present_restore";
        }
        opred_open_at[i] = NULL;
    }
    opred_open = 0;
}
/* Main-thread gate tick: a present failure stops the gate (184). */
static int opred_check_live(void) {
    return !opred_armed || (opred_mode != OPRED_PRESENT && opred_mode != OPRED_SWAP) ||
           !InterlockedCompareExchange64(&opred_failures, 0, 0);
}
