/* Render foot, part: slot 10's swaps before the original and the trace row after it. */

/* ---- Slot 10's swaps (after rshot_enter, before the original) ---- */

static int rfoot_enter(void) {
    const int window = rfoot_window;
    rfoot_window = 0;
    rfoot_swap_count = 0;
    memset(rfoot_drawn, 0, sizeof(rfoot_drawn));
    memset(rfoot_drawn_lift, 0, sizeof(rfoot_drawn_lift));
    const int mode = rfoot_mode_now(), follow = mode == RFOOT_FOLLOW || mode == RFOOT_CARRY;
    if (!window || (mode != RFOOT_MOVE && !follow) || !rfoot_armed ||
        !InterlockedCompareExchange(&rfoot_active, 0, 0) || !stats.active || (rfoot_s == 0 && !follow)) {
        return 0;
    }
    if (rfoot_open) {
        ++rfoot_nested;
        rfoot_fail("nested");
        return 0;
    }
    const double s = rfoot_s;
    rfoot_open_thread = GetCurrentThreadId();
    rfoot_open = 1;
    for (unsigned k = 1; k <= PILOT_SLOTS; k++) {
        const rfoot_item *it = &rfoot_items[k];
        const int followed = follow && it->place_ok;
        if (!it->valid || (!(it->motion && s != 0) && !followed)) {
            continue;
        }
        unsigned char *vc = rdisp_vc(it->object, rdisp_bank), *block = NULL;
        float now[16], shown[16];
        if (rshot_live(it->id) != it->object || !sample_read(vc + RDISP_VC_BLOCK, &block, 8) ||
            block != it->block || !sample_read(block, now, 64) || memcmp(now, it->pose, 64)) {
            ++rfoot_stale;
            continue;
        }
        rdisp_xf b, d;
        rdisp_xf_from(it->pose, &b);
        if (it->motion) {
            rdisp_advance(&b, it->dp, it->w, s, &d);
        } else {
            d = b;
        }
        if (followed) {
            double turn = 0;
            const double t = rfoot_follow_place(it, rfoot_pivot ? rfoot_tp : s, rfoot_pivot, &d, &turn);
            if (rfoot_pivot) {
                ++rfoot_pivot_frames;
                if (turn > rfoot_pivot_turn_max) {
                    rfoot_pivot_turn_max = turn;
                }
            }
            double lift = it->lift + (rfoot_pivot ? t : s) * it->lift_d;
            if (lift > RFOOT_LIFT_MAX) {
                lift = RFOOT_LIFT_MAX;
            }
            if (mode == RFOOT_CARRY) {
                const double feet = it->place_y + t * it->place_dy - RFOOT_EYE, moved = fabs(feet - d.t[1]);
                d.t[1] = feet;
                ++rfoot_carried;
                if (moved > rfoot_carry_max) {
                    rfoot_carry_max = moved;
                }
            } else if (lift > 0) {
                d.t[1] += lift;
            }
            if (lift > 0) {
                rfoot_drawn_lift[k] = (float)lift;
                ++rfoot_lifted;
                if (lift > rfoot_lift_max) {
                    rfoot_lift_max = lift;
                }
            }
        }
        memcpy(shown, it->pose, 64);
        rdisp_xf_to(&d, shown);
        unsigned char *mine = rfoot_blocks[rfoot_swap_count];
        if (!sample_read(block, mine, RDISP_BLOCK_BYTES)) {
            ++rfoot_stale;
            continue;
        }
        for (unsigned i = 0; i < 4; i++) {
            memcpy(mine + 16 * i, shown + 4 * i, 12);
        }
        if (InterlockedCompareExchangePointer((void *volatile *)(vc + RDISP_VC_BLOCK), mine, block) !=
            block) {
            ++rfoot_stale;
            continue;
        }
        rfoot_swaps[rfoot_swap_count].slot = vc + RDISP_VC_BLOCK;
        rfoot_swaps[rfoot_swap_count].engine = block;
        rfoot_swaps[rfoot_swap_count].mine = mine;
        ++rfoot_swap_count;
        ++rfoot_swapped;
        rfoot_drawn[k] = (unsigned char)(followed ? 2 : 1);
        if (followed) {
            ++rfoot_followed;
        }
        const double moved = fabs(s) * rdisp_norm3(it->dp);
        if (moved > rfoot_disp_max) {
            rfoot_disp_max = moved;
        }
    }
    if (!rfoot_swap_count) {
        rfoot_open = 0;
        return 0;
    }
    ++rfoot_frames;
    rfoot_stage = "live";
    return 1;
}
/* After the original (also on unwind): every pointer back by compare-and-swap; one that is not ours stops the
 * gate. */
static void rfoot_leave(int entered) {
    if (!entered) {
        return;
    }
    for (unsigned i = rfoot_swap_count; i-- > 0;) {
        rdisp_swap *w = &rfoot_swaps[i];
        if (InterlockedCompareExchangePointer((void *volatile *)w->slot, w->engine, w->mine) != w->mine) {
            ++rfoot_foreign;
            rfoot_fail("block_foreign");
        } else {
            ++rfoot_restores;
        }
    }
    rfoot_swap_count = 0;
    rfoot_open = 0;
}

/* ---- The trace: one row per drawn frame, after the original (the swaps still in place) ---- */

static void rfoot_frame(void) {
    if (!rfoot_rows_on || !rfoot_ring || !rfoot_armed || !InterlockedCompareExchange(&rfoot_active, 0, 0) ||
        !stats.active) {
        return;
    }
    unsigned bank = 2;
    if (!sample_read(X4P(RDISP_VIEW_INDEX), &bank, 4) || bank > 1) {
        return;
    }
    const uint64_t seq = (uint64_t)InterlockedIncrement64(&rfoot_row_seq) - 1u;
    rfoot_row *r = &rfoot_ring[seq % RFOOT_ROWS];
    memset(r, 0, sizeof(*r));
    r->seq = seq;
    r->tick = stats.issued;
    r->kind = (uint8_t)(InterlockedCompareExchange(&rmid_open, 0, 0)
                                ? 2
                                : InterlockedCompareExchange(&rf_frame_open, 0, 0) !=
                                          0); /* 2: a midstep frame */
    r->us = rf_freq() > 0 ? (rf_qpc() - rfoot_t0) * 1000000 / rf_freq() : 0;
    r->present_us = rf_freq() > 0 ? (rdisp_present_at() - rfoot_t0) * 1000000 / rf_freq() : 0;
    r->mode = (uint8_t)rfoot_mode_now();
    r->s_world = (float)rdisp_s_world;
    r->s_camera = (float)rdisp_s_camera;
    r->walking = (uint8_t)rdisp_walk_own();
    /* The camera in its zone: the view bank's entry of the zone, as slot 10 drew from it. */
    unsigned char *camera, *table, *entries, *anchor, *zone = NULL;
    uint64_t count = 0;
    unsigned char bytes[RDISP_CHAIN_MAX * RDISP_ENTRY];
    if (rdisp_table(bank, &camera, &table, &entries, &count, &anchor) &&
        sample_read(entries, bytes, (size_t)count * RDISP_ENTRY)) {
        for (unsigned i = 1; i < count && !zone; i++) {
            unsigned char *key = rdisp_entry_key(bytes, i);
            if (key && (key == rdisp_zone || rdisp_is_zone(key))) {
                float f[16];
                rdisp_entry_pose(bytes, i, f);
                zone = key;
                if (rdisp_finite(f)) {
                    for (unsigned j = 0; j < 3; j++) {
                        r->cam[j] = f[j];
                        r->fwd[j] = f[12 + j];
                    }
                    r->cam_ok = 1;
                }
            }
        }
    }
    const unsigned own = rfoot_own();
    for (unsigned k = 1; k <= PILOT_SLOTS && r->people < RFOOT_ROW_PEOPLE; k++) {
        const uint64_t id = (uint64_t)InterlockedCompareExchange64(&rfoot_ids[k], 0, 0);
        if (!id || k == own) {
            continue;
        }
        rfoot_person_row *p = &r->p[r->people];
        r->slot[r->people] = (uint8_t)k;
        ++r->people;
        p->id = (uint32_t)(id & 0xffffffu);
        p->drawn = rfoot_drawn[k];
        unsigned char *object = rshot_live(id), *block = NULL;
        float f[16];
        if (object && rfoot_is_npc(object) &&
            sample_read(rdisp_vc(object, bank) + RDISP_VC_BLOCK, &block, 8) && block &&
            sample_read(block, f, 64) && rdisp_finite(f)) {
            for (unsigned j = 0; j < 3; j++) {
                p->local[j] = f[j];
            }
            p->yaw = rfoot_yaw(f);
            p->ok = 1;
            rdisp_xf z;
            if (zone && rfoot_in_zone(object, bank, zone, &z)) {
                for (unsigned j = 0; j < 3; j++) {
                    p->zone[j] = (float)z.t[j];
                }
            }
            rfoot_anims(object, p);
        }
        float place[16], speed = 0;
        if (rfoot_player_place(k, place)) {
            for (unsigned j = 0; j < 3; j++) {
                p->player[j] = place[j];
            }
            p->player_yaw = rfoot_yaw(place);
            p->player_ok = 1;
        }
        p->ground = (int8_t)rfoot_player_ground(k, &speed);
        p->lift = rfoot_drawn_lift[k];
    }
    ++rfoot_rows_n;
}
