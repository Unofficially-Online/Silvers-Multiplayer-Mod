/* Pilot stock, part: this client's input dispatch in stock mode: each id recorded, run locally or refused. */

/* ---- X4's handlers of an id ---- */

static void pstk_async_fail(const char *why) {
    pnat_async_fail(why);
}
/* One handler of an id, called with the value the way X4's dispatcher of its kind passes it. */
static void pstk_call(void *handler, unsigned kind, int id, uint32_t value) {
    if (kind == PSTK_ACTION) {
        ((void (*)(int))handler)(id);
    } else if (kind == PSTK_STATE) {
        ((void (*)(int, unsigned char))handler)(id, (unsigned char)value);
    } else {
        float f;
        memcpy(&f, &value, 4);
        ((void (*)(int, float))handler)(id, f);
    }
}
/* Every handler X4 holds for one id, in X4's order. */
static void pstk_walk(unsigned char *header, unsigned kind, int id, uint32_t value) {
    pnat_node *upper = NULL, *n = pnat_first((pnat_node *)header, id, &upper);
    if (!n) {
        return;
    }
    while (n != upper) {
        pnat_node *next = pnat_next(n);
        pstk_call(n->handler, kind, id, value);
        n = next;
    }
}
/* A replayed id: every handler, except the camera's under slot 1's walking mouselook; X4's walking state
 * handler runs with the session's clock as its real time (pilot_foot). */
static void pstk_replay_walk(unsigned char *header, unsigned kind, int id, uint32_t value) {
    if (mfs_key_replayed(kind, id)) { /* a cutscene's key: X4's handler once, on every client */
        mfs_key_apply(id);
        return;
    }
    if (pcov_key_replayed(kind, id)) { /* the cover and stance keys, per slot */
        pcov_key_walk(header, kind, id, value);
        return;
    }
    pnat_node *upper = NULL, *n = pnat_first((pnat_node *)header, id, &upper);
    if (!n) {
        return;
    }
    while (n != upper) {
        pnat_node *next = pnat_next(n);
        if (pfoot_replay_skips(kind, id, n->handler)) {
        } else if (pfoot_replay_clock(kind, n->handler)) {
            pfoot_replay_state(n->handler, id, (unsigned char)value);
        } else if (pmag_key_walk(n->handler, kind, id, value)) {
            /* another player's magnet key: X4's case without the notice */
        } else {
            pstk_call(n->handler, kind, id, value);
        }
        n = next;
    }
}
/* Every handler a replayed id reaches must be a stock one (or the camera's, skipped above). */
static int pstk_replay_handlers_ok(unsigned char *map, const pstk_event *x) {
    if (mfs_key_replayed(x->kind, x->id)) {
        return 1; /* not walked: its handler alone (pstk_replay_walk) */
    }
    pnat_node *upper = NULL, *n = pnat_first((pnat_node *)(map + 0x40 * x->kind), x->id, &upper);
    for (; n && n != upper; n = pnat_next(n)) {
        if (!pstk_handler_ok(n->handler) && !pfoot_handler_ok(x->kind, x->id, n->handler) &&
            !pfoot_replay_skips(x->kind, x->id, n->handler)) {
            return 0;
        }
    }
    return 1;
}
static int pres_local_enter(void);
static void pres_local_leave(int entered); /* players/slots/pilot_present.h */
static int pslot_bank_u8(unsigned slot, unsigned rva, unsigned char *out);
static unsigned char *pslot_own_player(unsigned slot); /* players/slots/pilot_slots.h */
static void pdeath_note(const pstk_event *x); /* players/slots/pilot_death.h */
#ifndef X4MP_RUST_PILOT_PRESENT
static unsigned pres_slot;
#else /* the Rust state as players/slots/pilot_present/rust.h declares it, needed before it */
unsigned *x4pres_state_pres_slot(void);
#define pres_slot (*x4pres_state_pres_slot())
#endif
static int pres_has_seat(void);

/* ---- The focus rule ---- */

/* Two windows on one PC: keyboard and mouse only reach the window with the focus, a pad may reach both.
 * A control that engages is recorded only with the focus (a release always, so nothing stays held);
 * scripted input does not come through here. Tests: 1 focused, -1 not, 0 the real window. */
static int pstk_focus_forced;
static int pstk_focused(void) {
    if (pstk_focus_forced) {
        return pstk_focus_forced > 0;
    }
    DWORD owner = 0;
    HWND window = GetForegroundWindow();
    if (window) {
        GetWindowThreadProcessId(window, &owner);
    }
    return owner == GetCurrentProcessId();
}
/* X4's primary and secondary fire states and ranges. */
static int pstk_is_fire(unsigned kind, int id) {
    if (kind == PSTK_STATE) {
        return id == 0x18 || id == 0x19 || id == 0x30 || id == 0x31;
    }
    return kind == PSTK_RANGE && id >= 0x11 && id <= 0x14;
}
/* Whether a value engages its control (an action, a state on, a range off zero); a release always runs. */
static int pstk_engages(unsigned kind, uint32_t value) {
    if (kind == PSTK_ACTION) {
        return 1;
    }
    if (kind == PSTK_RANGE) {
        float f;
        memcpy(&f, &value, 4);
        return f != 0.0f;
    }
    return value != 0;
}

/* ---- Local keys ---- */

/* What this client's own input ran locally (presentation ids: camera, menus, map, targets), for the status:
 * local_keys= the last PSTK_LOCAL_KEYS action and state ids as tick:a|s:id ('*' scripted), local_ranges= the
 * range count, local_pressed= the scripted ones. */
#define PSTK_LOCAL_KEYS 8u
typedef struct {
    uint64_t tick;
    uint16_t id;
    unsigned char kind, scripted;
} pstk_local_key;
static pstk_local_key pstk_local_keys[PSTK_LOCAL_KEYS];
static uint64_t pstk_local_key_count;
static volatile LONG64 pstk_local_ranges, pstk_local_pressed;
static void pstk_local_note(unsigned kind, int id, int scripted) {
    if (kind == PSTK_RANGE) {
        InterlockedIncrement64(&pstk_local_ranges);
        return;
    }
    pstk_local_key *k = &pstk_local_keys[pstk_local_key_count++ % PSTK_LOCAL_KEYS];
    k->tick = stats.issued;
    k->id = (uint16_t)id;
    k->kind = (unsigned char)kind;
    k->scripted = (unsigned char)(scripted != 0);
}
/* The local keys oldest first, "-" without any; stops before an entry that does not fit. */
static void pstk_local_keys_text(char *out, size_t capacity) {
    size_t k = 0;
    const uint64_t first =
            pstk_local_key_count > PSTK_LOCAL_KEYS ? pstk_local_key_count - PSTK_LOCAL_KEYS : 0;
    if (capacity < 2) {
        if (capacity) {
            out[0] = 0;
        }
        return;
    }
    out[0] = '-';
    out[1] = 0;
    for (uint64_t i = first; i < pstk_local_key_count; i++) {
        const pstk_local_key *e = &pstk_local_keys[i % PSTK_LOCAL_KEYS];
        char item[48];
        int n = snprintf(item, sizeof(item), "%s%llu:%c:%x%s", k ? "," : "", (unsigned long long)e->tick,
                         e->kind == PSTK_ACTION ? 'a' : 's', e->id, e->scripted ? "*" : "");
        if (n <= 0 || k + (size_t)n + 1 > capacity) {
            break;
        }
        memcpy(out + k, item, (size_t)n + 1);
        k += (size_t)n;
    }
}
/* A presentation id through every handler X4 holds for it, as this client's own (in a presenting
 * client's scope). */
static void pstk_local_run(unsigned kind, unsigned char *map, int id, uint32_t value) {
    int presented = pres_local_enter();
    InterlockedIncrement(&uirep_dispatch_depth);
    pstk_walk(map + 0x40 * kind, kind, id, value);
    InterlockedDecrement(&uirep_dispatch_depth);
    pres_local_leave(presented);
}

/* ---- Mouselook while walking ---- */

/* Mouselook with slot 1 walking (pilot_foot): the camera's handlers here, the walking one in the replay. */
static void pstk_dispatch_split(unsigned char *map, int id, uint32_t value) {
    if (!pfoot_split_now()) { /* seated, nobody walking: a presentation id as before */
        if (pstk_engages(PSTK_RANGE, value) && !pstk_focused()) {
            InterlockedIncrement64(&pstk_local_unfocused);
            return;
        }
        pstk_local_note(PSTK_RANGE, id, 0);
        if (pres_slot && pilot_slots[pres_slot - 1].dead && !pres_has_seat()) {
            InterlockedIncrement64(&pstk_dropped);
            return;
        }
        pstk_local_run(PSTK_RANGE, map, id, value);
        return;
    }
    if (pstk_engages(PSTK_RANGE, value) && !pstk_focused()) {
        InterlockedIncrement64(&pstk_local_unfocused); /* the camera's part: focus rule */
    } else {
        int presented = pres_local_enter();
        pnat_node *upper = NULL, *n = pnat_first((pnat_node *)(map + 0x40 * PSTK_RANGE), id, &upper);
        InterlockedIncrement(&uirep_dispatch_depth);
        while (n && n != upper) {
            pnat_node *next = pnat_next(n);
            if (n->handler != pfoot_handler_ptrs[1]) {
                pstk_call(n->handler, PSTK_RANGE, id, value);
            }
            n = next;
        }
        InterlockedDecrement(&uirep_dispatch_depth);
        pres_local_leave(presented);
    }
    InterlockedIncrement64(&pfoot_split_local);
    /* slot 1's, or this client's own walking slot's */
    if (pstk_capturing && (pstk_capture_slot == 1 || pfoot_own_walking())) {
        if (pstk_engages(PSTK_RANGE, value) && !pstk_focused()) {
            InterlockedIncrement64(&pstk_unfocused);
            return;
        }
        if (pstk_engages(PSTK_RANGE, value) && !pfoot_look_record()) {
            return; /* its own device state decides here, not in the update */
        }
        if (pstk_record_event(PSTK_RANGE, (unsigned)id, value)) {
            InterlockedIncrement64(&pfoot_split_recorded);
        }
    }
}

/* ---- The pad's steering axis ---- */

/* The steering axis a pad sends: X4's handler makes STEERING_PRIMARY (0x15) or SECONDARY (0x16) the yaw or
 * the roll axis by the player's settings and the ship's steering mode. The owner's client makes the same
 * choice and records the axis it gives (STEERING_YAW 1 or STEERING_ROLL 3), so every client replays it as it
 * is. Slot k's mode is its stored bank's and its toggle its own player's. */
#define PSTK_AXIS_PRIMARY 0x15
#define PSTK_AXIS_SECONDARY 0x16
#define PSTK_AXIS_YAW 1u
#define PSTK_AXIS_ROLL 3u
#define PSTK_STEER_MODE 0x2f4b787u
#define PSTK_STEER_TOGGLE 0x6ab0u /* U::Player */
/* the input object: the set of inverted ranges (nodes: left +8, right +0x10, id +0x1c) */
#define PSTK_STEER_INVERTED 0x6340u
static unsigned char pstk_axis_drives[2]; /* the axis each range drives now */
/* pstk_cursor_own: cursor calls that had the own slot's mode or toggle in place of player 1's other one */
static volatile LONG64 pstk_axis_recorded, pstk_axis_zeroed, pstk_cursor_own;
static unsigned pstk_axis_of(int id, int adaptive, unsigned char toggle, unsigned char mode) {
    const int yaw = adaptive ? mode != toggle : !toggle;
    return yaw == (id == PSTK_AXIS_PRIMARY) ? PSTK_AXIS_YAW : PSTK_AXIS_ROLL;
}
static int pstk_axis_inverted(const unsigned char *input, int axis) {
    unsigned char *node = NULL;
    int id = 0, found = 0;
    if (!read_local(input + PSTK_STEER_INVERTED + 8, &node, 8)) {
        return 0;
    }
    for (unsigned steps = 0; node && steps < 64; steps++) {
        if (!read_local(node + 0x1c, &id, 4)) {
            return 0;
        }
        if (id == axis) {
            found = 1;
        }
        if (!read_local(node + (id < axis ? 0x10 : 8), &node, 8)) {
            return found;
        }
    }
    return found;
}
/* Slot's own steering mode and axis toggle (player 1's: the image's bank and X4's player). */
static void pstk_steer_own(unsigned slot, unsigned char *mode, unsigned char *toggle) {
    unsigned char *player = slot >= 2 ? pslot_own_player(slot) : pnat_player();
    if (slot < 2 || !pslot_bank_u8(slot, PSTK_STEER_MODE, mode)) {
        *mode = *PNAT_U8(PSTK_STEER_MODE);
    }
    if (!player || !read_local(player + PSTK_STEER_TOGGLE, toggle, 1)) {
        *toggle = 0;
    }
}
static void pstk_axis_dispatch(int id, uint32_t value) {
    unsigned char *input = NULL, adaptive[3] = {0}, mode = 0, toggle = 0;
    float f;
    memcpy(&f, &value, 4);
    if (!pstk_capturing) {
        InterlockedIncrement64(&pstk_dropped);
        return;
    }
    if (!isfinite(f) || !read_local(X4B(pnat_base, PNAT_INPUT), &input, 8) || !input ||
        !read_local(input + 0x9129, adaptive, 3)) {
        InterlockedIncrement64(&pstk_dropped);
        return;
    }
    if (pstk_engages(PSTK_RANGE, value) && !pstk_focused()) {
        InterlockedIncrement64(&pstk_unfocused);
        return;
    }
    pstk_steer_own(pstk_capture_slot, &mode, &toggle);
    const unsigned i = id == PSTK_AXIS_SECONDARY,
                   axis = pstk_axis_of(id, adaptive[0] || adaptive[2], toggle, mode),
                   was = pstk_axis_drives[i];
    if (was && was != axis && pstk_axis_drives[!i] != was && pstk_record_event(PSTK_RANGE, was, 0)) {
        InterlockedIncrement64(&pstk_axis_zeroed);
    }
    pstk_axis_drives[i] = (unsigned char)axis;
    if (f != 0.0f && pstk_axis_inverted(input, (int)axis)) {
        f = -f;
    }
    memcpy(&value, &f, 4);
    if (pstk_record_event(PSTK_RANGE, axis, f == 0.0f ? 0 : value)) {
        InterlockedIncrement64(&pstk_axis_recorded);
    }
}

/* ---- The dispatch ---- */

/* A dispatch on this client: presentation ids run (a presenting client acts as its own slot's player), replay
 * ids are recorded (the capturing client) or dropped, refused ids are logged. map: the dispatcher's
 * argument. */
static void pstk_dispatch(unsigned kind, unsigned char *map, int id, uint32_t value) {
    if (pfoot_armed && pnat_is_live() && pfoot_id(kind, id) == PFOOT_SPLIT_ID) {
        pstk_dispatch_split(map, id, value);
        return;
    }
    if (pnat_is_live() && mfs_key_replayed(kind, id)) { /* a cutscene's key */
        (void)mfs_key_local(map, id, 0);
        return;
    }
    if (kind == PSTK_RANGE && (id == PSTK_AXIS_PRIMARY || id == PSTK_AXIS_SECONDARY) && pnat_is_live()) {
        pstk_axis_dispatch(id, value);
        return;
    }
    unsigned verdict =
            pnat_is_live() ? pstk_verdict_slot(kind, id, pstk_capturing ? pstk_capture_slot : 1) : PSTK_LOCAL;
    if (verdict == PSTK_LOCAL) {
        if (pstk_engages(kind, value) && !pstk_focused()) { /* the focus rule; a release runs */
            InterlockedIncrement64(&pstk_local_unfocused);
            return;
        }
        pstk_local_note(kind, id, 0);
        /* A presenting client whose slot is dead, not in a suit: no player to act as (X4's is slot 1's). */
        if (pres_slot && pilot_slots[pres_slot - 1].dead && !pres_has_seat()) {
            InterlockedIncrement64(&pstk_dropped);
            return;
        }
        pstk_local_run(kind, map, id, value);
        return;
    }
    if (verdict == PSTK_REFUSE) {
        int shown = kind == PSTK_ACTION ? 1 : kind == PSTK_STATE ? (int)value : 0;
        if (kind == PSTK_RANGE) {
            float f;
            memcpy(&f, &value, 4);
            shown = fabsf(f) >= 0.1f ? (f > 0 ? 1 : -1) : 0;
        }
        /* Fire never runs in X4's own path here: with pilot fire its held state rides the record. */
        pnat_fire_input(kind, id, shown != 0);
        if (pfoot_armed && pfoot_id(kind, id) == PFOOT_REFUSE_ID) {
            InterlockedIncrement64(&pfoot_refused_pick);
        }
        if (pfire_armed && pstk_is_fire(kind, id)) {
            return;
        }
        pnat_refuse(kind, id, shown);
        return;
    }
    if (pstk_capturing && pstk_engages(kind, value) && !pstk_focused()) {
        InterlockedIncrement64(&pstk_unfocused);
        return;
    }
    if (pstk_capturing) {
        itime_mark(ITIME_KEYS, stats.issued);
        pstk_record_event(kind, (unsigned)id, value);
    } else {
        InterlockedIncrement64(&pstk_dropped);
    }
}
