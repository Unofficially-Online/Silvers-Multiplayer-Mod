/* Cover slots, part: the two keys: X4's handler cases for the slot's player, replayed with the stock
 * record. */

static void **pcov_vtable(const void *object) {
    void **vt = NULL;
    memcpy(&vt, object, 8);
    return vt;
}
static unsigned char *pcov_load(const unsigned char *at) {
    unsigned char *p = NULL;
    memcpy(&p, at, 8);
    return p;
}
static unsigned char *pcov_singleton(void) {
    unsigned char *universe = NULL, *player = NULL;
    if (!read_local(X4B(pcov_base, PCOV_UNIVERSE), &universe, 8) || !universe ||
        !read_local(universe + 0x230, &player, 8)) {
        return NULL;
    }
    return player;
}
static unsigned pcov_own_slot(void) {
    return pcov_own_slot_test ? pcov_own_slot_test : pstk_capture_slot ? pstk_capture_slot : 1u;
}
/* A faction's ID, as X4's getters answer it: its std::string at +0x10 (inline below 16 characters). */
static const char *pcov_faction_id(const unsigned char *faction) {
    uint64_t capacity = 0;
    if (!faction || !read_local(faction + 0x28, &capacity, 8)) {
        return "";
    }
    return capacity < 16u ? (const char *)(faction + 0x10) : (const char *)pcov_load(faction + 0x10);
}
static unsigned char pcov_has_cover(unsigned char *player) {
    return ((unsigned char (*)(void *))pcov_vtable(player)[PCOV_SLOT_HAS_COVER])(player);
}
static void pcov_set_cover(unsigned char *object, unsigned char *faction) {
    ((void (*)(void *, void *, unsigned char))pcov_vtable(object)[PCOV_SLOT_SET_COVER])(object, faction, 1);
}
static void pcov_notice(unsigned slot, int action, int state) {
    if (slot <= PILOT_SLOTS && action == PCOV_KEY_COVER) {
        pcov_last_state[slot] = (unsigned char)state;
    }
    if (slot != pcov_own_slot()) {
        InterlockedIncrement64(&pcov_held);
        return;
    } /* X4's notice: the slot's own client only */
    InterlockedIncrement64(&pcov_shown);
    pcov_fn.notice(pcov_load(X4B(pcov_base, PCOV_NOTICE_OWNER)), action, state, 0x4d,
                   X4B(pcov_base, PCOV_NOTICE_DATA));
}
/* X4's TOGGLE_COVER case (0x71c2a1), for the singleton (the slot's player in its scope). */
static void pcov_cover_key(unsigned slot, unsigned char *player) {
    void *out = NULL;
    pcov_fn.occupied(NULL, &out);
    unsigned char *ship = out;
    if (!ship) {
        InterlockedIncrement64(&pcov_none);
        return;
    }
    unsigned char *faction = pcov_fn.ability(player, ship);
    if (faction) { /* the ship's cover ability (a story's): its faction, off while the player wears a cover */
        pcov_notice(slot, PCOV_KEY_COVER, pcov_has_cover(player) ? 0x14 : 2);
        pcov_set_cover(ship, pcov_has_cover(player) ? NULL : faction);
        return;
    }
    if (!((unsigned char (*)(void *))pcov_vtable(ship)[PCOV_SLOT_COVERABLE])(ship)) {
        InterlockedIncrement64(&pcov_none);
        return;
    }
    unsigned char *last = pcov_load(player + PCOV_PLAYER_LAST);
    pcov_notice(slot, PCOV_KEY_COVER, pcov_has_cover(player) ? 0x14 : last ? 2 : 0x22);
    pcov_set_cover(ship, pcov_has_cover(player) ? NULL : last);
}
/* X4's TOGGLE_STANCE case (0x71c3e8): the next stance of the ship's list; after the last, none when the
 * defaults' word +0x1468 is 0, else the first again. */
static void pcov_stance_key(unsigned slot) {
    void *out = NULL;
    pcov_fn.occupied(NULL, &out);
    unsigned char *ship = out;
    if (!ship) {
        InterlockedIncrement64(&pcov_none);
        return;
    }
    unsigned char *defaults = pcov_fn.defaults(pcov_load(ship + PCOV_SHIP_MACRO));
    unsigned char **begin = (unsigned char **)pcov_load(defaults + PCOV_DEF_STANCES),
                  **end = (unsigned char **)pcov_load(defaults + PCOV_DEF_STANCES + 8);
    if (begin == end || !pcov_fn.stance_can(ship)) {
        InterlockedIncrement64(&pcov_none);
        return;
    }
    unsigned char *current = pcov_load(ship + PCOV_SHIP_STANCE), *next = NULL;
    if (!current) {
        next = begin[0];
    } else {
        unsigned char **at = begin;
        while (at != end && *at != current) {
            at++;
        }
        if ((size_t)(at - begin) + 1u < (size_t)(end - begin)) {
            next = at[1];
        } else if (pcov_load(pcov_fn.defaults(pcov_load(ship + PCOV_SHIP_MACRO)) + PCOV_DEF_STANCE_NONE)) {
            next = begin[0];
        }
    }
    pcov_notice(slot, PCOV_KEY_STANCE, 2);
    if (next) {
        pcov_fn.stance_set(ship, next);
    } else {
        pcov_fn.stance_off(ship);
    }
}
/* players/input/pilot_stock.h: a replayed id of this module (the keys ride the record while it is
 * installed). */
static int pcov_key_replayed(unsigned kind, int id) {
    return pcov_installed && kind == PSTK_ACTION && (id == PCOV_KEY_COVER || id == PCOV_KEY_STANCE);
}
/* The replay of one key: every handler the id reaches as pstk_replay_walk calls them, X4's player handler
 * restated. */
static void pcov_key_walk(unsigned char *header, unsigned kind, int id, uint32_t value) {
    pnat_node *upper = NULL, *n = pnat_first((pnat_node *)header, id, &upper);
    const unsigned slot = pstk_scope_slot ? pstk_scope_slot : 1u;
    for (; n && n != upper; n = pnat_next(n)) {
        if (n->handler != (void *)(X4P(PCOV_HANDLER))) {
            pstk_call(n->handler, kind, id, value);
            continue;
        }
        unsigned char *player = pcov_singleton();
        InterlockedIncrement64(&pcov_keys[id == PCOV_KEY_STANCE]);
        if (slot <= PILOT_SLOTS) {
            InterlockedIncrement64(&pcov_key_slots[slot]);
        }
        if (!player) {
            InterlockedIncrement64(&pcov_none);
            continue;
        }
        __try {
            if (id == PCOV_KEY_COVER) {
                pcov_cover_key(slot, player);
                void *out = NULL;
                pcov_fn.occupied(NULL, &out);
                unsigned char *ship = out;
                if (ship && slot <= PILOT_SLOTS) {
                    void *pilot = NULL;
                    ((void **(*)(void *, void **))pcov_vtable(ship)[PCOV_SLOT_PILOT])(ship, &pilot);
                    pcov_last_key[slot][0] = pilot == (void *)player ? 'P' : pilot ? 'n' : '0';
                    pcov_last_key[slot][1] = pcov_load(ship + PCOV_OBJECT_COVER) ? 'y' : 'n';
                    pcov_last_key[slot][2] = pcov_load(player + PCOV_PLAYER_COVER) ? 'y' : 'n';
                    pcov_last_key[slot][3] = 0;
                }
            } else {
                pcov_stance_key(slot);
            }
        } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                     : EXCEPTION_CONTINUE_SEARCH) {
            InterlockedIncrement64(&pcov_faults);
        }
    }
}
