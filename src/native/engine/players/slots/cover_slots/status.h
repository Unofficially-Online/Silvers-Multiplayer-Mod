/* Cover slots, part: the look row and the status row. */

/* gate.cover_slots_look(k): slot k's cover as the simulation holds it (canonical, read only): its ship's
 * cover owner, its player's, the ability's faction for the ship, the last chosen one, whether the cooldown is
 * over, the last notice, the last key's pilot and covers (pcov_last_key). */
static int pcov_look(unsigned k, char *out, size_t capacity) {
    unsigned char *player = k == 1                       ? pslot_p1
                            : k >= 2 && k <= PILOT_SLOTS ? pslots[k].player
                                                         : NULL,
                  *ship = NULL;
    double now = 0;
    /* also with the module off (a measurement of X4's own state): its pins hold, X4's functions are called as
     * they are */
    if (!pcov_installed && image && !pcov_base) {
        if (!pcov_pins_checked) {
            pcov_pins_checked = pcov_check_pins(image) ? 1 : -1;
        }
        if (pcov_pins_checked == 1) {
            pcov_fns_init();
        }
    }
    if (!pcov_base || !pcov_fn.ability || !player) {
        return snprintf(out, capacity, "slot=%u none", k);
    }
    if (k == 1) {
        void *out_ship = NULL;
        if (!pstk_scope_slot) {
            pcov_fn.occupied(NULL, &out_ship);
        }
        ship = out_ship;
    } else if (pslots[k].seated) {
        ship = pslots[k].ship;
    }
    const char *ship_cover = "-", *player_cover = "-", *ability = "-", *last = "-";
    unsigned char can = 0;
    __try {
        if (ship) {
            unsigned char *f = pcov_load(ship + PCOV_OBJECT_COVER);
            ship_cover = f ? pcov_faction_id(f) : "none";
            f = pcov_fn.ability(player, ship);
            ability = f ? pcov_faction_id(f) : "none";
        }
        {
            unsigned char *f = pcov_load(player + PCOV_PLAYER_COVER);
            player_cover = f ? pcov_faction_id(f) : "none";
        }
        {
            unsigned char *f = pcov_load(player + PCOV_PLAYER_LAST);
            last = f ? pcov_faction_id(f) : "none";
        }
        can = pnat_time_tls(&now) ? pcov_can_for(player, now) : 0;
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        return snprintf(out, capacity, "slot=%u fault", k);
    }
    unsigned char *stance = ship ? pcov_load(ship + PCOV_SHIP_STANCE) : NULL;
    return snprintf(
            out, capacity,
            "slot=%u ship=%s ship_cover=%s player_cover=%s ability=%s last=%s stance=%s can=%u notice=%x key=%s",
            k, ship ? "yes" : "none", ship_cover, player_cover, ability, last, stance ? "on" : "none", can,
            k <= PILOT_SLOTS ? pcov_last_state[k] : 0u,
            k <= PILOT_SLOTS && pcov_last_key[k][0] ? pcov_last_key[k] : "-");
}
static int pcov_status(char *out, size_t capacity) {
    int n = snprintf(
            out, capacity,
            "installed=%d keys=%lld/%lld shown=%lld held=%lld none=%lld failures=%lld reads_slot=%lld/%lld/%lld/%lld "
            "reads_stock=%lld/%lld/%lld/%lld why=%s slots=",
            pcov_installed, (long long)pcov_keys[0], (long long)pcov_keys[1], (long long)pcov_shown,
            (long long)pcov_held, (long long)pcov_none, (long long)pcov_faults, (long long)pcov_reads_slot[0],
            (long long)pcov_reads_slot[1], (long long)pcov_reads_slot[2], (long long)pcov_reads_slot[3],
            (long long)pcov_reads_stock[0], (long long)pcov_reads_stock[1], (long long)pcov_reads_stock[2],
            (long long)pcov_reads_stock[3], pcov_why);
    for (unsigned k = 1; n > 0 && (size_t)n < capacity && k <= PILOT_SLOTS; k++) {
        n += snprintf(out + n, capacity - (size_t)n, "%s%lld", k > 1 ? "/" : "",
                      (long long)pcov_key_slots[k]);
    }
    return n > 0 && (size_t)n < capacity ? n : 0;
}
