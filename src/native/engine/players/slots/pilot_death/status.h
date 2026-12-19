/* Pilot death, part: the PILOT_DEATH_STATUS row's fields, also in pilot_stock's row; keys and order fixed. */

/* ---- Status ---- */

static int pdeath_status(char *out, size_t capacity) {
    int n = snprintf(out, capacity,
                     " death=%s death_why=%s dead=%x delay=%u suit=%d guard=%d game_overs=%lld seats=%u/%u",
                     pdeath_stage, pdeath_why, pdeath_dead, pdeath_delay, pdeath_suit, pdeath_guard_installed,
                     (long long)pdeath_game_overs, pdeath_released, pdeath_retired);
    unsigned losses = 0;
    for (unsigned k = 1; n > 0 && (size_t)n < capacity && k <= pilot_slot_count; k++) {
        const pdeath_slot *d = &pdeath_slots[k - 1];
        int more = snprintf(out + n, capacity - (size_t)n, " d%u=%u/%u/%u/%llu%s%s%s", k, d->state, d->deaths,
                            d->respawns, (unsigned long long)d->dead_tick, d->in_suit ? "/suit" : "",
                            d->lost ? "/lost" : "",
                            d->out == 1   ? "/out1"
                            : d->out == 2 ? "/out2"
                                          : "");
        if (more < 0) {
            return 0;
        }
        n += more;
        losses += d->losses;
    }
    if (n > 0 && (size_t)n < capacity) {
        n += snprintf(out + n, capacity - (size_t)n, " losses=%u",
                      losses); /* ships lost while off the seat */
    }
    if (n > 0 && (size_t)n < capacity) {
        n += snprintf(out + n, capacity - (size_t)n,
                      " taken=%llu enter=%d/%lld/%lld/%lld/%lld/%lld/%lld/%lld",
                      (unsigned long long)pvehk_taken_in, pvehk_enter_installed, (long long)pvehk_enters,
                      (long long)pvehk_enters_else, (long long)pvehk_aboards, (long long)pvehk_enters_x4,
                      (long long)pvehk_board_no_home, (long long)pvehk_enters_unscoped,
                      (long long)pvehk_board_others);
    }
    if (n > 0 && (size_t)n < capacity) {
        n += snprintf(out + n, capacity - (size_t)n, " fade=%d/%lld/%lld", pvehk_fade_installed,
                      (long long)pvehk_fades_shown, (long long)pvehk_fades_kept);
    }
    if (n > 0 && (size_t)n < capacity) {
        n += snprintf(out + n, capacity - (size_t)n, " menu=%d/%lld/%lld seatconv=%d/%lld/%lld",
                      pvehk_menu_installed, (long long)pvehk_menus_shown, (long long)pvehk_menus_kept,
                      pvehk_menu_conv, (long long)pvehk_menu_conv_kept, (long long)pvehk_menu_conv_cancelled);
    }
    if (n > 0 && (size_t)n < capacity) {
        n += snprintf(
                out + n, capacity - (size_t)n,
                " events=%d/%lld/%d/%lld deliver=%lld/%lld/%lld/%lld kill=%d/%lld leak=%d/%lld did=%d/%d/%lld seen=",
                pvehk_events_on, (long long)pvehk_events_posted, pvehk_events_more,
                (long long)pvehk_events_unscoped, (long long)pvehk_delivered_scoped,
                (long long)pvehk_delivered_plain, (long long)pvehk_delivered_inside,
                (long long)pvehk_delivered_unseated, pvehk_did_sites[PVEHK_DID_KILL].installed,
                (long long)pvehk_did_sites[PVEHK_DID_KILL].told, pvehk_did_sites[PVEHK_DID_LEAK].installed,
                (long long)pvehk_did_sites[PVEHK_DID_LEAK].told, pvehk_did_installed(), (int)PVEHK_DID_SITES,
                pvehk_did_told());
    }
    if (n > 0 && (size_t)n < capacity) {
        n += pvehk_did_seen(out + n, capacity - (size_t)n);
    }
    if (n > 0 && (size_t)n < capacity) {
        const int more = pkup_status(out + n, capacity - (size_t)n);
        if (!more) {
            return 0;
        }
        n += more;
    }
    if (n > 0 && (size_t)n < capacity) {
        n += snprintf(out + n, capacity - (size_t)n, " due=%d/%lld/%s shared=%d/%lld/%lld/%lld/%lld",
                      pvehk_due_installed, (long long)pvehk_due_batched, pvehk_due_why, pvehk_forward_on,
                      (long long)pvehk_forward_events, (long long)pvehk_forward_calls,
                      (long long)pvehk_forward_owned, (long long)pvehk_forward_over);
    }
    if (n > 0 && (size_t)n < capacity) {
        const int more = pvehk_computer_status(out + n, capacity - (size_t)n);
        if (!more) {
            return 0;
        }
        n += more;
    }
    if (n > 0 && (size_t)n < capacity) {
        const int more = pvehk_place_status(out + n, capacity - (size_t)n);
        if (!more) {
            return 0;
        }
        n += more;
    }
    if (n > 0 && (size_t)n < capacity) {
        n += snprintf(out + n, capacity - (size_t)n, " scan=%d/%lld/%lld scanposts=%d/%u/%lld",
                      pvehk_scan_installed, (long long)pvehk_scans_scoped, (long long)pvehk_scans_plain,
                      pvehk_scan_posts_installed, PVEHK_SCAN_POSTS, (long long)pvehk_scan_posts_forwarded);
    }
    if (n > 0 && (size_t)n < capacity) {
        n += snprintf(out + n, capacity - (size_t)n, " poll=%d/%lld/%lld", pvehk_poll_on,
                      (long long)pvehk_polls, (long long)pvehk_poll_entered);
    }
    if (n > 0 && (size_t)n < capacity) {
        n += snprintf(out + n, capacity - (size_t)n, " zone=%d/%lld/%lld", pvehk_zone_installed,
                      (long long)pvehk_zone_own, (long long)pvehk_zone_none);
    }
    if (n > 0 && (size_t)n < capacity) {
        /* slot 1: adopted vehicles, suits left, in a suit, on foot into a ship */
        n += snprintf(out + n, capacity - (size_t)n, " vehicle=%llu/%llu/%d/%llu",
                      (unsigned long long)pveh_adopts, (unsigned long long)pveh_lefts, pveh_in_suit,
                      (unsigned long long)pveh_aboards);
    }
    if (n > 0 && (size_t)n < capacity) {
        /* slots 2..N: into a suit, home again, dock keys given to X4; suit weapons grouped, faults */
        n += snprintf(out + n, capacity - (size_t)n, " airlock=%llu/%llu/%llu/%llu/%u",
                      (unsigned long long)pvehk_outs, (unsigned long long)pvehk_homes,
                      (unsigned long long)pvehk_far, (unsigned long long)pvehk_weapons, pvehk_equip_faults);
    }
    if (n > 0 && (size_t)n < capacity) {
        /* every slot: deaths lived on in the suit where they came; slots 2..N: homes gone while out in the
         * suit */
        unsigned stays = 0, gone = 0;
        for (unsigned k = 1; k <= pilot_slot_count; k++) {
            stays += pdeath_slots[k - 1].stays;
            gone += pdeath_slots[k - 1].gone;
        }
        n += snprintf(out + n, capacity - (size_t)n, " stay=%u/%u", stays, gone);
    }
    if (n > 0 && (size_t)n < capacity) {
        /* slots 2..N: ware lists for MD, launchers given ammunition, faults */
        n += snprintf(out + n, capacity - (size_t)n, " suitkit=%llu/%llu/%u", (unsigned long long)psuit_lists,
                      (unsigned long long)psuit_launchers, psuit_faults);
    }
    if (n > 0 && (size_t)n < capacity) {
        /* slots 2..N: suits started as X4's eject starts them, skipped, why, the last velocity */
        n += snprintf(out + n, capacity - (size_t)n, " launch=%llu/%llu/%s/%.3f,%.3f,%.3f",
                      (unsigned long long)pvehk_launches, (unsigned long long)pvehk_launch_skips,
                      pvehk_launch_why, pvehk_launch_velocity[0], pvehk_launch_velocity[1],
                      pvehk_launch_velocity[2]);
    }
    if (n > 0 && (size_t)n < capacity) {
        /* slots 2..N: the eject's later steps given, suit hatches opened, ships without one */
        n += snprintf(out + n, capacity - (size_t)n, " exit=%llu/%llu/%llu",
                      (unsigned long long)pvehk_x.counts[0], (unsigned long long)pvehk_x.counts[1],
                      (unsigned long long)pvehk_x.counts[2]);
    }
    return n > 0 && (size_t)n < capacity ? n : 0;
}
