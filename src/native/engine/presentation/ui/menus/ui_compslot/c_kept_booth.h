/* UI compslot, part: a transporter trip's booths at the press and the carry (release 7c2bf1c34). Diagnostics,
 * reads only, C in both builds of the module: players 1 and 2's entries of the trip's booths at the press (the
 * menu's "Travel to" at the apply, before and after X4's export, whose effects start the booth's animation only
 * from rest 4) and at the carry (before and after it: players/on_foot/pilot_foot_transport). Each entry
 * state.queued(hex).count; state -1: no entry. Status booth= in the bodies' row (players/on_foot/pilot_foot_body).
 * Release 7abdff868: the same snapshots of each player's nearby entry (status booth_door=), and the press keeps
 * the booth doors X4 locked for a second player's trip in its noted travel, so every player's door pass holds
 * them closed until the carry (players/on_foot/pilot_foot_transport.h pftr_door_held).
 * Release 005f15811: a rider's departure door that only the rider has (a distant dock) finishes its opening at
 * the press and its uncounted close at the carry (uics_departure_motion, uics_departure_rest). */

static struct {
    uint64_t tick;
    unsigned slot;
    int e[2][2][3], door[2][2][3];
} pftr_snaps[PFTR_SNAPS];
static volatile LONG64 pftr_snap_count;
static int pftr_snap_int(const unsigned char *entry, unsigned at) {
    int v = 0;
    memcpy(&v, entry + at, 4);
    return v;
}
static void pftr_snap(unsigned which, unsigned slot, unsigned char *from, unsigned char *from_connection,
                      unsigned char *to, unsigned char *to_connection) {
    if (which >= PFTR_SNAPS) {
        return;
    }
    pftr_snaps[which].tick = stats.issued;
    pftr_snaps[which].slot = slot;
    for (unsigned p = 0; p < 2; p++) {
        unsigned char *const player = uics_slot_player(p + 1);
        for (unsigned b = 0; b < 2; b++) {
            unsigned char *const c = b ? to : from, *const r = b ? to_connection : from_connection;
            unsigned char *const e = player && c && r ? uics_part_entry(player, c, r) : NULL;
            int *const o = pftr_snaps[which].e[p][b];
            o[0] = -1;
            o[1] = o[2] = 0;
            if (e) {
                o[0] = pftr_snap_int(e, UICS_ENTRY_STATE);
                o[1] = pftr_snap_int(e, UICS_ENTRY_QUEUED);
                o[2] = pftr_snap_int(e, UICS_ENTRY_COUNT);
            }
            const unsigned char *const door = uics_entry_in(player, c, r, 1);
            int *const d = pftr_snaps[which].door[p][b];
            d[0] = door ? pftr_snap_int(door, UICS_ENTRY_STATE) : -1;
            d[1] = door ? door[UICS_ENTRY_LOCKED] : 0;
            d[2] = door ? pftr_snap_int(door, UICS_ENTRY_COUNT) : 0;
        }
    }
    InterlockedIncrement64(&pftr_snap_count);
}
/* The press. Resolve the floor ID, not a component pointer: the booth under the presser's controller, as X4's
 * execute reads it (its floor ID +0x390, the part +0x398 and the part's connection +0x170). Keep both ends
 * across the synchronous export so a change of floor cannot move the second reading to a different booth. */
typedef struct {
    unsigned char *component[2], *record[2];
    int unlocked[2];
} pftr_press;
static unsigned char *(*pftr_fpc_test)(unsigned char *player); /* tests: in place of pfslot_fpc_of */
static unsigned char *uics_part_record(unsigned char *component, const char *name);
static pftr_press pftr_before(unsigned slot, unsigned char *to, const char *name) {
    pftr_press press = {0};
    unsigned char *const player = uics_slot_player(slot);
    unsigned char *fpc = NULL, *part = NULL;
    uint64_t floor = 0;
    if (player) {
        __try {
            fpc = pftr_fpc_test ? pftr_fpc_test(player) : pfslot_fpc_of(player);
            if (fpc && read_local(fpc + 0x390, &floor, 8) && floor && read_local(fpc + 0x398, &part, 8) &&
                part && read_local(part + 0x170, &press.record[0], 8)) {
                press.component[0] = uirep_component(floor);
            }
        } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                     : EXCEPTION_CONTINUE_SEARCH) {
        }
    }
    press.component[1] = to;
    press.record[1] = uics_part_record(to, name);
    for (unsigned b = 0; b < 2; b++) {
        const unsigned char *door = uics_entry_in(player, press.component[b], press.record[b], 1);
        press.unlocked[b] = door && !door[UICS_ENTRY_LOCKED];
    }
    pftr_snap(PFTR_SNAP_PRESS, slot, press.component[0], press.record[0], to, press.record[1]);
    return press;
}
/* ui_compslot/parts.h (the Rust exports in the Rust build of the module) */
static int uics_entry_int(const unsigned char *entry, unsigned at);
static void uics_entry_rest(unsigned char *entry, int state);
/* At a distant dock only the rider may have this door. Its opening can then be left
 * without a completion listener. Finish that opening on a fresh departure lock so the
 * normal locked-door pass can start closing it. Finish an uncounted close only after
 * X4 unlocks the door at the carry. Never change a shared door or a pending request. */
static void uics_departure_motion(unsigned char *component, unsigned char *record, unsigned char *door,
                                  int opening) {
    const void *box = NULL;
    if (!pftr_doors_on || !door || (door[UICS_ENTRY_LOCKED] != 0) != opening ||
        uics_entry_int(door, UICS_ENTRY_STATE) != (opening ? 1 : 3) ||
        uics_entry_int(door, UICS_ENTRY_COUNT) || uics_entry_int(door, UICS_ENTRY_QUEUED) ||
        !read_local(door + 8, &box, 8) || !box) {
        return;
    }
    unsigned char *const first = uics_slot_player(1);
    if (!first || uics_entry_in(first, component, record, 1)) {
        return;
    }
    uics_entry_rest(door, opening ? 2 : 4);
}
/* At the carry (players/on_foot/pilot_foot_transport.h pftr_slot_carry, Rust slot_carry.rs): a second player's
 * departure door. */
static void uics_departure_rest(unsigned char *player, unsigned char *component, unsigned char *connection) {
    if (!pftr_doors_on || !player || player == uics_slot_player(1)) {
        return;
    }
    uics_departure_motion(component, connection, uics_entry_in(player, component, connection, 1), 0);
}
/* After X4's export: the snapshot, then a second player's booth doors its export locked, kept in its noted
 * travel (wait: NULL when the export faulted or for player 1). */
static void pftr_after(unsigned slot, const pftr_press *press, pftr_wait *wait) {
    pftr_snap(PFTR_SNAP_PRESSED, slot, press->component[0], press->record[0], press->component[1],
              press->record[1]);
    if (!pftr_doors_on || !wait || slot < 2 || wait->slot != slot) {
        return;
    }
    for (unsigned b = 0; b < 2; b++) {
        if (!press->unlocked[b]) {
            continue;
        }
        unsigned char *door = uics_entry_in(uics_slot_player(slot), press->component[b], press->record[b], 1);
        const void *connection = NULL;
        if (!door || !door[UICS_ENTRY_LOCKED] || !read_local(door, &connection, 8) || !connection) {
            continue;
        }
        wait->doors[b] = (pftr_door){press->component[b], connection};
        pftr_door_until = wait->tick + PFTR_DOOR_TICKS;
        if (b == 0) {
            uics_departure_motion(press->component[b], press->record[b], door, 1);
        }
    }
}
/* The Rust twin's apply (events_apply.rs) keeps its press here across X4's export: one apply at a time, on the
 * frame thread. Unused by the C apply, which keeps it on its stack. */
static __attribute__((unused)) pftr_press pftr_pressing;
/* booth=<snapshots>/<tick>@<slot>:<p1 from>,<p1 to>,<p2 from>,<p2 to> per snapshot (press, pressed, carry,
 * carried), then booth_door=<switch>:<held>:<held closing>/<the nearby entries in the same order,
 * state.locked.count>, appended to the bodies' row: its length, 0 when booth= does not fit; booth_door= is left
 * out when it does not fit. */
static int pftr_booth_status(char *out, size_t capacity) {
    int n = snprintf(out, capacity, " booth=%lld", (long long)pftr_snap_count);
    for (unsigned w = 0; w < PFTR_SNAPS && n > 0 && (size_t)n < capacity; w++) {
        const int *const e = &pftr_snaps[w].e[0][0][0];
        n += snprintf(out + n, capacity - (size_t)n, "/%llu@%u:%d.%x.%d,%d.%x.%d,%d.%x.%d,%d.%x.%d",
                      (unsigned long long)pftr_snaps[w].tick, pftr_snaps[w].slot, e[0], e[1], e[2], e[3],
                      e[4], e[5], e[6], e[7], e[8], e[9], e[10], e[11]);
    }
    if (n <= 0 || (size_t)n >= capacity) {
        return 0;
    }
    const int before = n;
    n += snprintf(out + n, capacity - (size_t)n, " booth_door=%d:%lld:%lld", pftr_doors_on,
                  (long long)pftr_door_hits, (long long)pftr_door_closing);
    for (unsigned w = 0; w < PFTR_SNAPS && n > 0 && (size_t)n < capacity; w++) {
        const int *const d = &pftr_snaps[w].door[0][0][0];
        n += snprintf(out + n, capacity - (size_t)n, "/%d.%d.%d,%d.%d.%d,%d.%d.%d,%d.%d.%d", d[0], d[1], d[2],
                      d[3], d[4], d[5], d[6], d[7], d[8], d[9], d[10], d[11]);
    }
    if (n <= 0 || (size_t)n >= capacity) {
        out[before] = 0;
        return before;
    }
    return n;
}
