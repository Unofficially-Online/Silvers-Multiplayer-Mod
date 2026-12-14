/* Pilot predict, part: one prediction step per slot and tick; arm; the step rate switch. */

static void predict_slot_reset(predict_slot *p) {
    memset(p->ring, 0, sizeof(p->ring));
    memset(&p->correction, 0, sizeof(p->correction));
    p->have_end = 0;
    ++p->resets;
}
static void predict_check(predict_slot *p, const predict_entry *now) {
    if (!now->predicted || now->made + predict_horizon != now->tick) {
        return;
    }
    if (now->pframe != now->frame) {
        ++p->skipped;
        return;
    }
    for (unsigned k = 0; k < PREDICT_KINDS; k++) {
        double dp = predict_distance(&now->made_pose[k], &now->sim),
               da = predict_angle(now->made_pose[k].r, now->sim.r);
        predict_stat_add(&p->pos[k], dp, predict_pos_edges);
        predict_stat_add(&p->ang[k], da, predict_ang_edges);
        if (k == PREDICT_MODEL) {
            p->last_pos = dp;
            p->last_ang = da;
        }
    }
    ++p->checked;
}
/* One admitted tick for one slot: sample, fit, check the prediction made h
 * ticks ago, predict h ticks ahead and update the display path. */
static void predict_slot_frame(unsigned index, uint64_t tick) {
    predict_slot *p = &predict_slots[index];
    pilot_slot *s = &pilot_slots[index];
    predict_entry *now = &p->ring[tick % PREDICT_RING], *before = &p->ring[(tick - 1) % PREDICT_RING];
    predict_pose pose;
    uint64_t frame = 0;
    float limits[8], native[8], sim[12];
    unsigned keep = now->tick == tick && now->predicted;
    predict_entry saved = *now;
    memset(now, 0, sizeof(*now));
    now->tick = tick;
    if (keep) {
        now->predicted = 1;
        now->made = saved.made;
        now->pframe = saved.pframe;
        memcpy(now->made_pose, saved.made_pose, sizeof(now->made_pose));
    }
    LONG64 applied[2] = {InterlockedCompareExchange64(&s->applied[0], 0, 0),
                         InterlockedCompareExchange64(&s->applied[1], 0, 0)};
    now->driven = p->applied_known && s->driving && applied[0] - p->applied_prev[0] == 3 &&
                  applied[1] - p->applied_prev[1] == 3;
    p->applied_prev[0] = applied[0];
    p->applied_prev[1] = applied[1];
    p->applied_known = 1;
    p->present_ready = 0;
    if (!predict_sample(s, &pose, &frame, limits, native, sim)) {
        ++p->bad_reads;
        predict_slot_reset(p);
        return;
    }
    int view = predict_view_check(p, s, sim, frame);
    now->valid = 1;
    now->sim = pose;
    now->frame = frame;
    memcpy(now->native, native, sizeof(native));
    ++p->samples;
    if (before->valid && before->tick == tick - 1) {
        if (before->frame != frame) {
            ++p->frame_changes;
            predict_slot_reset(p);
            *now = (predict_entry){0};
            now->tick = tick;
            now->valid = 1;
            now->sim = pose;
            now->frame = frame;
            return;
        }
        predict_rates(&before->sim, &pose, PREDICT_DT, now->rates);
        now->rates_valid = 1;
        if (before->rates_valid && now->driven) {
            double raw[PREDICT_AXES];
            predict_targets(&s->record, limits, raw);
            predict_calibrate(&p->model, before->rates, now->rates, raw);
        } else if (!now->driven) {
            ++p->undriven;
        }
    }
    predict_check(p, now);
    if (!now->rates_valid) {
        return;
    }
    /* Predict S(T+h). */
    double raw[PREDICT_HORIZON_MAX][PREDICT_AXES], end_rates[PREDICT_AXES],
            constant[PREDICT_HORIZON_MAX][PREDICT_AXES];
    unsigned h = predict_horizon;
    predict_pose model, dead, display;
    p->missing_records += predict_future(index + 1, tick, h, limits, s->driving ? &s->record : NULL, raw);
    predict_run(&p->model, &pose, now->rates, (const double (*)[PREDICT_AXES])raw, h, &model, end_rates);
    predict_model frozen;
    predict_model_reset(&frozen);
    memset(constant, 0, sizeof(constant));
    predict_run(&frozen, &pose, now->rates, (const double (*)[PREDICT_AXES])constant, h, &dead, NULL);
    /* Display: continue the previous path one step with the newest target. */
    if (p->have_end && p->end_tick + 1 == tick + h) {
        predict_pose continuation = p->end;
        double v[PREDICT_AXES];
        memcpy(v, p->end_rates, sizeof(v));
        predict_step(&p->model, v, raw[h - 1]);
        predict_advance(&continuation, v, PREDICT_DT);
        double lambda = predict_tau_ms ? exp(-1000.0 * PREDICT_DT / (double)predict_tau_ms) : 0.0;
        if (predict_smooth(&p->correction, &continuation, &model, lambda)) {
            ++p->snaps;
        }
    } else {
        memset(&p->correction, 0, sizeof(p->correction));
    }
    predict_offset_apply(&model, &p->correction, &display);
    p->end = model;
    memcpy(p->end_rates, end_rates, sizeof(end_rates));
    p->end_tick = tick + h;
    p->have_end = 1;
    p->display = display;
    p->display_tick = tick;
    if (predict_mode == PREDICT_PRESENT && view && index + 1 == stats.slot) {
        if (predict_distance(&display, &pose) > PREDICT_PRESENT_POSITION ||
            predict_angle(display.r, pose.r) > PREDICT_PRESENT_ANGLE) {
            ++p->present_bounds;
        } else {
            memcpy(p->present_sim, sim, sizeof(p->present_sim));
            predict_floats(&display, p->present_shown);
            p->present_tick = tick;
            p->present_ready = 1;
        }
    }
    predict_entry *target = &p->ring[(tick + h) % PREDICT_RING];
    memset(target, 0, sizeof(*target));
    target->tick = tick + h;
    target->predicted = 1;
    target->made = tick;
    target->pframe = frame;
    target->made_pose[PREDICT_MODEL] = model;
    target->made_pose[PREDICT_DEAD] = dead;
    target->made_pose[PREDICT_NONE] = pose;
    target->made_pose[PREDICT_DISPLAY] = display;
    ++p->predictions;
}
/* Once per tick, guarded reads: is the player camera under this client's slot ship, and is its view-block
 * cache filled before slot 10? Diagnostics for the present mode's later stages. */
static void predict_camera_sample(void) {
    unsigned char *universe = NULL, *camera = NULL, *attached = NULL;
    uint64_t cached = 0;
    if (stats.slot < 1 || stats.slot > pilot_slot_count) {
        return;
    }
    const pilot_slot *s = &pilot_slots[stats.slot - 1];
    if (!read_local(X4P(PREDICT_UNIVERSE), &universe, 8) || !universe ||
        !read_local(universe + PREDICT_PLAYER_CAMERA, &camera, 8) || !camera ||
        !read_local(camera + PREDICT_CAMERA_BLOCKS, &cached, 8) ||
        !read_local(camera + PREDICT_CAMERA_ATTACHED, &attached, 8)) {
        ++predict_camera_unreadable;
        return;
    }
    ++predict_camera_samples;
    if (cached) {
        ++predict_camera_cached;
    }
    for (unsigned depth = 0; attached && s->object && depth < 4; depth++) {
        if (attached == s->object) {
            ++predict_camera_on_ship;
            break;
        }
        if (!read_local(attached + 0x70, &attached, 8)) {
            break;
        }
    }
}
/* Before the window: needs the armed piloting prototype. Wire source predicts
 * this client's slot with the wire delay as horizon (horizon must be 0 or
 * equal); script source predicts every slot with horizon 1..30. */
static int predict_arm(int mode, unsigned horizon, unsigned tau_ms) {
    if (predict_armed) {
        return mode == predict_mode &&
               (horizon == predict_horizon || (!horizon && pilot_source == PILOT_SOURCE_WIRE)) &&
               tau_ms == predict_tau_ms && stats.active;
    }
    if ((mode != PREDICT_OBSERVE && mode != PREDICT_PRESENT) || !pilot_armed || !stats.active ||
        tau_ms > PREDICT_TAU_MAX_MS) {
        return 0;
    }
    if (mode == PREDICT_PRESENT && (!render_rng_installed || render_rng_mode != RENDER_RNG_SPLIT ||
                                    stats.slot < 1 || stats.slot > pilot_slot_count || !predict_pins())) {
        predict_stage = "present_refused";
        return 0;
    }
    if (pilot_source == PILOT_SOURCE_WIRE) {
        if (horizon && horizon != pilot_delay) {
            return 0;
        }
        horizon = pilot_delay;
        if (stats.slot < 1 || stats.slot > pilot_slot_count) {
            return 0;
        }
    } else if (pilot_source != PILOT_SOURCE_SCRIPT || !horizon) {
        return 0;
    }
    if (horizon < 1 || horizon > PREDICT_HORIZON_MAX || horizon >= PREDICT_RING / 2) {
        return 0;
    }
    memset(predict_slots, 0, sizeof(predict_slots));
    for (unsigned i = 0; i < pilot_slot_count; i++) {
        predict_slots[i].enabled = pilot_source == PILOT_SOURCE_SCRIPT || i + 1 == stats.slot;
        predict_model_reset(&predict_slots[i].model);
    }
    predict_mode = mode;
    predict_horizon = horizon;
    predict_tau_ms = tau_ms;
    predict_frames = 0;
    predict_last_tick = 0;
    predict_present_open = 0;
    predict_present_block = NULL;
    predict_camera_samples = predict_camera_cached = predict_camera_on_ship = predict_camera_unreadable = 0;
    predict_armed = 1;
    predict_stage = "armed";
    return 1;
}
/* Once per admitted tick on the UI thread (slot 6), after the pilot frame. */
static int predict_frame(uint64_t tick) {
    if (!predict_armed) {
        return 0;
    }
    if (!tick || tick <= predict_last_tick || pilot_frame_tick != tick) {
        InterlockedIncrement64(&predict_failures);
        predict_stage = "tick";
        return 0;
    }
    for (unsigned i = 0; i < pilot_slot_count; i++) {
        if (predict_slots[i].enabled) {
            predict_slot_frame(i, tick);
        }
    }
    predict_camera_sample();
    predict_last_tick = tick;
    ++predict_frames;
    predict_stage = "live";
    return 1;
}
/* The dynamic step rate switched (core/tick_rate.h): the largest changes per step scale with the step. */
static __attribute__((unused)) void predict_rate_switched(unsigned from_hz, unsigned to_hz) {
    if (!from_hz || !to_hz || from_hz == to_hz) {
        return;
    }
    const double f = (double)from_hz / (double)to_hz;
    for (unsigned s = 0; s < PILOT_SLOTS; s++) {
        for (unsigned i = 0; i < PREDICT_AXES; i++) {
            predict_slots[s].model.up[i] *= f;
            predict_slots[s].model.down[i] *= f;
        }
    }
}
