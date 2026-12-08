/* Pilot slots, part: the slots' part of the stock piloting's status row. */

/* ---- Status ---- */
static int pslot_status(char *out, size_t capacity) {
    int n = snprintf(
            out, capacity,
            " slots=%s slots_why=%s slots_mask=%x hook=%d updates=%lld/%lld routes=%lld/%lld/%lld canonical_gone=%lld"
            " seat_live=%d:%lld:%lld first_stores=%d:%lld:%lld post=%d:%lld:%lld:%lld:%lld:%lld bare=%lld start_posts=%lld",
            pslot_stage, pslot_why, pslot_mask, pslot_hook_installed, (long long)pslot_updates,
            (long long)pslot_hook_calls, (long long)pslot_route_hits[0], (long long)pslot_route_hits[1],
            (long long)pslot_route_hits[2], (long long)pslot_canonical_gone, pslot_seat_live_pose,
            (long long)pslot_seat_live_seats, (long long)pslot_seat_live_cleared, pslot_first_stores,
            (long long)pslot_first_absent, (long long)pslot_take_flags, pslot_post_on,
            (long long)pslot_post_swaps, (long long)pslot_post_same, (long long)pslot_post_taken,
            (long long)pslot_post_unreadable, (long long)pslot_post_lost, (long long)pilot_bare,
            (long long)pslot_start_posts);
    /* each slot's last resolve ("-" resolved, else where it stopped), then what a bare hull lacked */
    for (unsigned i = 0; n > 0 && (size_t)n < capacity && i < pilot_slot_count && i < PILOT_SLOTS; i++) {
        n += snprintf(out + n, capacity - (size_t)n, "%s%u:%s%s%s", i ? "," : " resolve=", i + 1,
                      pilot_slots[i].why ? pilot_slots[i].why : "?", pilot_slots[i].bare ? "/" : "",
                      pilot_slots[i].bare ? (pilot_slots[i].bare_why ? pilot_slots[i].bare_why : "?") : "");
    }
    if (n <= 0 || (size_t)n >= capacity) {
        return 0;
    }
    for (unsigned k = 2; n > 0 && (size_t)n < capacity && k <= PILOT_SLOTS; k++) {
        pslot_slot *s = &pslots[k];
        if (!(pslot_mask >> (k - 1) & 1u)) {
            continue;
        }
        uint32_t first = 2166136261u;
        for (unsigned i = 0; i < s->first_length; i++) {
            first = (first ^ s->first[i]) * 16777619u;
        }
        int more = snprintf(
                out + n, capacity - (size_t)n, " s%u=%d/%u/%d/%lld/%lld/%lld/%lld/%lld/%lld/%lld/%x/%08x", k,
                s->seated, s->authority, !s->roomless, (long long)s->scopes, (long long)s->updates,
                (long long)s->upkeep, (long long)s->environment, (long long)s->owner, (long long)s->replays,
                (long long)s->refused, s->auth_parts, s->first_length ? first : 0u);
        if (more < 0) {
            return 0;
        }
        n += more;
        {
            uint32_t bits = 0;
            memcpy(&bits, &s->throttle, 4); /* diagnostics: its smoothed throttle and its stored input bank */
            more = n > 0 && (size_t)n < capacity ? snprintf(out + n, capacity - (size_t)n, " u%u=%08x/%08x",
                                                            k, bits, pslot_bank_fnv(s))
                                                 : -1;
            if (more < 0) {
                return 0;
            }
            n += more;
        }
    }
    {
        int more =
                n > 0 && (size_t)n < capacity
                        ? snprintf(
                                  out + n, capacity - (size_t)n,
                                  " upd=%016llx/%016llx/%llu lookup=%d/%lld takeflag=%d hud=%d/%lld/%lld/%lld/%lld ctl_end=%d/%lld/%lld dockq=%lld/%lld contact=%lld/%lld ctl_inside=%lld",
                                  (unsigned long long)pslot_hook_now, (unsigned long long)pslot_pass_now,
                                  (unsigned long long)pslot_pass_tick, pslot_lookup_installed,
                                  (long long)pslot_lookup_empty, pslot_flag_installed, phud_installed,
                                  (long long)phud_seen, (long long)phud_kept, (long long)phud_delivered,
                                  (long long)phud_faults, pslot_ctl_end_installed,
                                  (long long)pslot_ctl_ends_scoped, (long long)pslot_ctl_ends_plain,
                                  (long long)pslot_dockq_scoped, (long long)pslot_dockq_plain,
                                  (long long)pslot_contact_scoped, (long long)pslot_contact_plain,
                                  (long long)pslot_ctl_ends_inside)
                        : -1;
        if (more < 0) {
            return 0;
        }
        n += more;
    }
    { /* the HUD's last deliveries, newest first (diagnostic) and the own slot's last edge (-1 none) */
        int more = n > 0 && (size_t)n < capacity
                           ? snprintf(out + n, capacity - (size_t)n, " hud_last=%d", phud_state)
                           : -1;
        if (more < 0) {
            return 0;
        }
        n += more;
        for (unsigned i = 0; i < PHUD_RECENT && i < phud_recent_n; i++) {
            const unsigned at = (phud_recent_n - 1u - i) % PHUD_RECENT;
            more = (size_t)n < capacity
                           ? snprintf(out + n, capacity - (size_t)n, ",%u@%llu", phud_recent[at].which,
                                      (unsigned long long)phud_recent[at].tick)
                           : -1;
            if (more < 0) {
                return 0;
            }
            n += more;
        }
    }
    { /* failed leaves/the last check/its slot/the parent's ID and the seat's; seats that kept P_k's parent */
        int more = n > 0 && (size_t)n < capacity
                           ? snprintf(out + n, capacity - (size_t)n,
                                      " leave=%lld/%s/%u/%llx/%llx unseat_kept=%lld",
                                      (long long)pslot_leave_fails, pslot_leave_last ? pslot_leave_last : "-",
                                      pslot_leave_slot, (unsigned long long)pslot_leave_parent_id,
                                      (unsigned long long)pslot_leave_at_id, (long long)pslot_unseat_kept)
                           : -1;
        if (more < 0) {
            return 0;
        }
        n += more;
    }
    n = prat_status(out, capacity, n);
    for (unsigned i = 0, first = 1; n > 0 && (size_t)n < capacity && i < PSLOT_VT_SLOTS; i++) {
        if (!pslot_getter_out[i]) {
            continue;
        }
        int more = snprintf(out + n, capacity - (size_t)n, "%s%u:%lld", first ? " getters_out=" : ",", i,
                            (long long)pslot_getter_out[i]);
        if (more < 0) {
            return 0;
        }
        n += more;
        first = 0;
    }
    for (unsigned i = 0, first = 1; n > 0 && (size_t)n < capacity && i < PSLOT_VT_SLOTS; i++) {
        if (!pslot_getter_render[i]) {
            continue;
        }
        int more = snprintf(out + n, capacity - (size_t)n, "%s%u:%lld", first ? " getters_render=" : ",", i,
                            (long long)pslot_getter_render[i]);
        if (more < 0) {
            return 0;
        }
        n += more;
        first = 0;
    }
    return n > 0 && (size_t)n < capacity ? n : 0;
}
