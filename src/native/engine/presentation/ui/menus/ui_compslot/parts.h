/* Apply a scoped lift, locker or door press. */
static int uics_entry_int(const unsigned char *entry, unsigned at) {
    int v = 0;
    memcpy(&v, entry + at, 4);
    return v;
}
static void uics_entry_set(unsigned char *entry, unsigned at, int v) {
    memcpy(entry + at, &v, 4);
}
static int uics_part_rest(int state) {
    return state == 3 ? 4 : state == 1 ? 2 : state;
}

static void uics_entry_rest(unsigned char *entry, int state) {
    const double none = -1.0;
    uics_entry_set(entry, UICS_ENTRY_STATE, state);
    uics_entry_set(entry, UICS_ENTRY_QUEUED, 0);
    uics_entry_set(entry, UICS_ENTRY_COUNT, 0);
    memcpy(entry + UICS_ENTRY_TIMES, &none, 8);
    memcpy(entry + UICS_ENTRY_TIMES + 8, &none, 8);
}

#include "presentation/ui/menus/ui_compslot/groups_settle.h"

/* Mirror the animation on the first player's entry and rest the other entries. */
static void uics_part_finish(unsigned char *p1, unsigned char *own, unsigned char *first,
                             unsigned char *component, unsigned char *record) {
    unsigned char *const rec = first ? first : own;
    const int now = uics_entry_int(own, UICS_ENTRY_STATE);
    if (own != rec) {
        memcpy(rec + UICS_ENTRY_STATE, own + UICS_ENTRY_STATE, 12);
        memcpy(rec + UICS_ENTRY_TIMES, own + UICS_ENTRY_TIMES, 16);
    }
    if (own != rec || !first) {
        uics_entry_rest(own, uics_part_rest(now));
    }

    for (unsigned k = 1; k <= PILOT_SLOTS; k++) {
        unsigned char *const player = k == 1 ? p1 : uics_slot_player(k),
                             *const entry = player ? uics_part_entry(player, component, record) : NULL;
        if (entry && entry != rec && entry != own) {
            uics_entry_rest(entry, uics_part_rest(now));
        }
    }
}

/* Player one's entry tracks the animation. Other slots reach rest at the same simulation step. */
static const char *uics_part_press(unsigned char *presser, unsigned char *p1, unsigned char *component,
                                   unsigned char *record, const char *name) {
    InterlockedIncrement64(&uics_part_pressed);
    if (!uics_part_docked(component, record)) {
        InterlockedIncrement64(&uics_part_undocked);
        return "undocked";
    }
    unsigned char *own = uics_part_entry(presser, component, record);
    unsigned char *const first = !p1 ? NULL : p1 == presser ? own : uics_part_entry(p1, component, record);
    if (!own && first) {
        own = first;
        presser = p1;
        InterlockedIncrement64(&uics_part_p1);
    }
    if (!own) {
        InterlockedIncrement64(&uics_part_none);
        return "no_entry";
    }
    unsigned char *const rec = first ? first : own;
    int state = uics_entry_int(rec, UICS_ENTRY_STATE);
    if (state == 1 || state == 3) {
        if (first) {
            InterlockedIncrement64(&uics_part_moving);
            return "moving";
        }
        state = uics_part_rest(state);
        InterlockedIncrement64(&uics_part_ended);
    }
    if (state != 2 && state != 4) {
        InterlockedIncrement64(&uics_part_none);
        return "state";
    }
    if (!uics_can_toggle()) {
        InterlockedIncrement64(&uics_part_none);
        return "toggle";
    }
    if (own != rec || !first) {
        uics_entry_rest(own, state);
    }
    if (!uics_toggle(presser, component, record)) {
        return "fault";
    }
    /* While the presser's entry still holds the animation's times. */
    pflift_press(presser, component, own, name);
    uics_part_finish(p1, own, first, component, record);
    if (uics_group_after_on) {
        (void)uics_group_rest_all(component, record);
    }
    InterlockedIncrement64(&uics_part_toggled);
    return NULL;
}

/* Find the first record with the connection's signed-byte hash in the sorted template records. */
static unsigned char *uics_part_record(unsigned char *component, const char *name) {
    uint64_t hash = 0x811c9dc5u;
    unsigned char *template_ = NULL, *begin = NULL, *end = NULL;
    for (const char *c = name; c && *c; c++) {
        hash = hash * 0x1000193u ^ (uint64_t)(int64_t)(signed char)*c;
    }
    if (!component || !name || !*name || !uics_part_read(component + UICS_TEMPLATE, &template_, 8) ||
        !template_ || !x4_std_vector_read_begin_at(template_ + UICS_TEMPLATE_RECORDS, &begin, 8) ||
        !x4_std_vector_read_end_at(template_ + UICS_TEMPLATE_RECORDS, &end, 8) || !begin || end < begin) {
        return NULL;
    }
    size_t lo = 0, hi = (size_t)(end - begin) / UICS_RECORD_SIZE;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        uint64_t at = 0;
        if (!uics_part_read(begin + mid * UICS_RECORD_SIZE + UICS_RECORD_HASH, &at, 8)) {
            return NULL;
        }
        if (at < hash) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    uint64_t found = 0;
    return lo < (size_t)(end - begin) / UICS_RECORD_SIZE &&
                           uics_part_read(begin + lo * UICS_RECORD_SIZE + UICS_RECORD_HASH, &found, 8) &&
                           found == hash
                   ? begin + lo * UICS_RECORD_SIZE
                   : NULL;
}

/* Check the walking scope before raising an immediate platform event. */
static const char *uics_part_run(unsigned slot, unsigned char *component, const char *name) {
    unsigned char *const record = uics_part_record_test ? uics_part_record_test(component, name)
                                                        : uics_part_record(component, name);
    if (!record || (slot >= 2 && (pstk_scope_slot != slot || !pfslot_walking_fpc(slot)))) {
        InterlockedIncrement64(&uics_stale);
        return record ? "scope" : "record";
    }
    const char *refused =
            uics_part_press(uics_slot_player(slot), uics_slot_player(1), component, record, name);
    InterlockedIncrement64(refused ? &uics_stale : &uics_applied);
    return refused;
}

/* The end of a walking slot's own transporter event. X4's listener completes only the universe player's
 * entry (as in uics_part_press). The slot's booth can stay at 1 with no animation running or request
 * queued, even after X4 has ended both effects. A terminal requires its group's rest state 4. */
static int uics_transporter_rest(unsigned char *player, unsigned char *component, unsigned char *connection) {
    unsigned char *const e = uics_part_entry(player, component, connection);
    if (!e || e[UICS_ENTRY_LOCKED] || uics_entry_int(e, UICS_ENTRY_COUNT)) {
        return 0;
    }
    const int state = uics_entry_int(e, UICS_ENTRY_STATE), queued = uics_entry_int(e, UICS_ENTRY_QUEUED);
    if ((state != 1 && state != 3) || (queued && queued != 0x23)) {
        return 0;
    }
    uics_entry_rest(e, 4);
    return 1;
}

/* A trip can leave the next rider's entry moving forever. Check both booths for each distinct player. */
static unsigned uics_transporter_rest_all(unsigned char *from, unsigned char *source, unsigned char *to,
                                          unsigned char *target) {
    unsigned char *seen[PILOT_SLOTS];
    unsigned n = 0, rested = 0;
    for (unsigned k = 1; k <= PILOT_SLOTS; k++) {
        unsigned char *const player = uics_slot_player(k);
        int twice = 0;
        if (!player) {
            continue;
        }
        for (unsigned i = 0; i < n; i++) {
            twice |= seen[i] == player;
        }
        if (twice) {
            continue;
        }
        seen[n++] = player;
        if (from && source) {
            rested += (unsigned)uics_transporter_rest(player, from, source);
        }
        if (to && target && (to != from || target != source)) {
            rested += (unsigned)uics_transporter_rest(player, to, target);
        }
    }
    return rested;
}
