/* Render foot, part: the step's sample, at slot 10's entry in a step frame. */

/* ---- The step's sample (step frame, slot 10 entry, after rshot_sample) ---- */

static void rfoot_sample(void) {
    rfoot_window = 0;
    if (!rfoot_armed || !InterlockedCompareExchange(&rfoot_active, 0, 0) || !stats.active) {
        return;
    }
    rfoot_window = 1;
    rfoot_s = rdisp_window ? rdisp_s_world : 0.0;
    int held = 0;
    rfoot_tp = rfoot_pivot_time(rdisp_window ? rdisp_s_time : 0.0, rdisp_window ? fpred_shift : 0.0, &held);
    if (held && rfoot_pivot) {
        ++rfoot_pivot_held;
    }
    if (rfoot_mode == RFOOT_CYCLE) {
        rdisp_walk_on = rfoot_mode_now() != RFOOT_OBSERVE;
    }
    if (InterlockedCompareExchange(&rf_frame_open, 0, 0)) {
        return; /* a render-only frame: the last step's sample */
    }
    unsigned bank = 2;
    if (!sample_read(X4P(RDISP_VIEW_INDEX), &bank, 4) || bank > 1) {
        for (unsigned k = 0; k <= PILOT_SLOTS; k++) {
            rfoot_items[k].valid = 0;
        }
        return;
    }
    ++rfoot_samples;
    const unsigned own = rfoot_own();
    for (unsigned k = 1; k <= PILOT_SLOTS; k++) {
        rfoot_item *it = &rfoot_items[k];
        rfoot_item was = *it;
        const uint64_t id = (uint64_t)InterlockedCompareExchange64(&rfoot_ids[k], 0, 0);
        it->valid = it->motion = it->snap = 0;
        if (!id || k == own) {
            continue;
        }
        unsigned char *object = rshot_live(id);
        if (!object) {
            ++rfoot_dead;
            continue;
        }
        if (!rfoot_is_npc(object)) {
            ++rfoot_not_npc;
            continue;
        }
        unsigned char *vc = rdisp_vc(object, bank);
        if (!sample_read(vc, &it->parent, 8) || !it->parent ||
            !sample_read(vc + RDISP_VC_BLOCK, &it->block, 8) || !it->block || ((uintptr_t)it->block & 15) ||
            !sample_read(it->block, it->pose, 64) || !rdisp_finite(it->pose)) {
            ++rfoot_no_block;
            continue;
        }
        it->object = object;
        it->id = id;
        it->tick = stats.issued;
        it->valid = 1;
        ++rfoot_sampled;
        /* its player's own place, in the figure's room only (the follow) */
        it->place_ok = it->place_motion = 0;
        it->place_room = NULL;
        it->ground = -1;
        it->lift = it->lift_d = 0;
        float place[16];
        if ((rfoot_mode == RFOOT_FOLLOW || rfoot_mode == RFOOT_CARRY || rfoot_mode == RFOOT_CYCLE) &&
            rfoot_player_place(k, place)) {
            unsigned char *room = rfoot_player_room(k);
            float there[16]; /* the player's place in the figure's room */
            const int same = room && room == it->parent,
                      across = !same && room && rfoot_across(room, it->parent, bank, place, there);
            if (same) {
                memcpy(there, place, 64);
                rfoot_ride(k, it->parent, bank, there);
            }
            if (same || across) {
                const int consecutive =
                        was.valid && was.place_ok && was.place_room == room && was.tick + 1 == stats.issued;
                if (across) {
                    ++rfoot_place_across;
                }
                it->place_ok = 1;
                it->place_room = room;
                it->place[0] = there[0];
                it->place[1] = there[2];
                it->place[2] = rfoot_yaw(there);
                it->place_y = there[1];
                it->place_dy = 0;
                ++rfoot_places;
                if (consecutive) {
                    it->place_d[0] = it->place[0] - was.place[0];
                    it->place_d[1] = it->place[1] - was.place[1];
                    it->place_d[2] = rfoot_wrap(it->place[2] - was.place[2]);
                    it->place_dy = it->place_y - was.place_y;
                    if (hypot(it->place_d[0], it->place_d[1]) > RFOOT_SNAP_M ||
                        fabs(it->place_d[2]) > RDISP_SNAP_ANGLE || fabs(it->place_dy) > RFOOT_SNAP_M) {
                        ++rfoot_place_snaps;
                    } else {
                        it->place_motion = 1;
                    }
                }
                /* the jump: on the ground the floor, in the air the lift over it and its change since the
                 * step */
                float speed = 0;
                const int ground = rfoot_player_ground(k, &speed);
                const double height = (double)place[1]; /* the player's own */
                it->ground = (signed char)ground;
                if (ground == 1) {
                    if (fabs(speed) < RFOOT_FLOOR_SPEED) {
                        rfoot_floor[k] = height;
                        rfoot_floor_room[k] = room;
                        ++rfoot_floors;
                    }
                } else if (ground == 0) {
                    ++rfoot_airborne;
                    if (rfoot_floor_room[k] != room) {
                        ++rfoot_no_floor;
                    } else {
                        const double lift = height - rfoot_floor[k];
                        if (lift > RFOOT_LIFT_MAX) {
                            ++rfoot_lift_wild;
                        } else if (lift > 0) {
                            it->lift = lift;
                        }
                    }
                }
                if (consecutive) {
                    it->lift_d = it->lift - was.lift;
                }
            } else {
                ++rfoot_place_other_room;
            }
        }
        if (!was.valid || was.object != object || was.id != id || was.tick + 1 != stats.issued) {
            ++rfoot_first;
            continue;
        }
        if (was.parent != it->parent) {
            ++rfoot_reparented;
            continue;
        }
        if (!memcmp(was.pose, it->pose, 64)) {
            ++rfoot_still;
            continue;
        }
        rdisp_xf a, b;
        rdisp_xf_from(was.pose, &a);
        rdisp_xf_from(it->pose, &b);
        rdisp_motion_of(&a, &b, it->dp, it->w);
        if (rdisp_norm3(it->dp) > RFOOT_SNAP_M || rdisp_norm3(it->w) > RDISP_SNAP_ANGLE) {
            it->snap = 1;
            ++rfoot_snaps;
        } else {
            it->motion = 1;
            ++rfoot_moved;
        }
    }
}
