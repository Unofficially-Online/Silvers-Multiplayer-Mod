/* Pilot fire, part: the trigger a slot wants this tick, and the step at path_release. */

/* ---- The trigger a slot wants ---- */

static unsigned char pfire_wanted(const pilot_slot *s, unsigned slot, uint64_t tick) {
    if (pilot_slot_silent(slot, tick, pilot_delay)) {
        return 0; /* absent (hot join): no trigger before its first record */
    }
    if (pfire_mode == PFIRE_SCRIPT) {
        return (!pfire_script_mask || (pfire_script_mask >> (slot - 1) & 1u)) && tick >= pilot_start &&
               (tick - pilot_start + slot * 7) % 120 < 30;
    }
    if (pnat_mode == PNAT_MODE_STOCK && (pstk_slot_mask >> (slot - 1) & 1u)) {
        return pstk_fire_tick[slot - 1] == tick && pstk_fire_on[slot - 1];
    }
    return s->driving && (s->record.buttons & 1) && !(s->record.mode & PILOT_MODE_TRAVEL);
}

/* ---- The step (path_release, MoveWorker) ---- */

/* path_release, MoveWorker, after the pilot frame for this tick is published. */
static int pfire_before_release(void) {
    if (!pfire_armed) {
        return 1;
    }
    uint64_t tick = stats.issued;
    if (pilot_frame_tick != tick) {
        pfire_stage = "frame";
        return 0;
    }
    for (unsigned i = 0; i < pilot_slot_count; i++) {
        pilot_slot *s = &pilot_slots[i];
        pfire_slot *f = &pfire_slots[i];
        if (tick < pilot_start || !s->resolved || !pilot_slot_enrolled(i + 1, tick)) {
            continue; /* absent: its guns stay its AI's */
        }
        if (pfire_stock_mask >> i & 1u) {
            continue; /* test: a stock reference, X4's own controllers */
        }
        if (uirep_families & UIREP_FAMILY_MISSILES) {
            pfire_missiles_tick(s, i + 1, tick, tick > pilot_stop);
        }
        if (tick > pilot_stop) {
            if (!pfire_end(s, f, i + 1)) {
                return 0;
            }
            continue;
        }
        if (!f->leased && !pfire_lease(f, s->object)) {
            pfire_stage = "lease";
            return 0;
        }
        if (!f->leased) {
            continue;
        }
        /* The UI replay's weapon family changes a slot's active group, the same tick on every client: the old
         * guns' triggers are cleared and the new group is leased. */
        int32_t group = 0;
        if ((uirep_families & UIREP_FAMILY_WEAPONS) && read_local(s->object + PFIRE_ACTIVE, &group, 4) &&
            group != f->group) {
            if (!pfire_end(s, f, i + 1)) {
                return 0;
            }
            f->leased = 0;
            f->count = 0;
            ++pfire_relets;
            if (!pfire_lease(f, s->object)) {
                pfire_stage = "lease";
                return 0;
            }
            if (!f->leased) {
                continue;
            }
        } else if ((uirep_families & UIREP_FAMILY_WEAPONS) && !pfire_follow(f, s->object)) {
            pfire_stage = "follow";
            return 0;
        }
        unsigned char want = pfire_wanted(s, i + 1, tick);
        if (!pfire_hold(s, f, i + 1, want)) {
            return 0;
        }
        if (want) {
            ++pfire_triggered;
        }
    }
    pfire_tick = tick;
    ++pfire_frames;
    pfire_stage = "live";
    return 1;
}
