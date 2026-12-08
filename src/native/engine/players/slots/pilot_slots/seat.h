/* Pilot slots, part: a seat: the take of the ship's controls in slot k's scope, C_k's vtable copy, control
 * posts, a continued session's saved starts, and late seats. */

/* ---- Control posts ---- */

/* The next seat without a take (set by its caller, cleared here): no controller, as the docked seat has it.
 * The suit's way into a ship seats a slot so and stands it up at once, as X4 puts its own player on foot
 * there. */
static int pslot_seat_untaken;
/* The control positions by name: X4's table at 0x6cf1600, a vector at +0x40..+0x48 of 32-byte strings; a
 * position is its index (X4 reads names[player +0x6ab8]). Read only. */
#define PSLOT_POST_NAMES 0x6cf1600u
#define PSLOT_POST_NAME_MAX 40u
static int pslot_post_name(int index, char *out, size_t capacity) {
    unsigned char *table = NULL, *begin = NULL, *end = NULL, *entry;
    const unsigned char *text;
    uint64_t length = 0, room = 0;
    if (index <= 0 || !pnat_base || !read_local(X4B(pnat_base, PSLOT_POST_NAMES), &table, 8) || !table ||
        !read_local(table + 0x40, &begin, 8) || !read_local(table + 0x48, &end, 8) || !begin || end < begin ||
        (uint64_t)(end - begin) / 32u <= (uint64_t)index) {
        return 0;
    }
    entry = begin + 32u * (size_t)index;
    text = entry;
    if (!read_local(entry + 0x10, &length, 8) || !read_local(entry + 0x18, &room, 8) || !length ||
        length >= capacity || length > PSLOT_POST_NAME_MAX) {
        return 0;
    }
    if (room >= 0x10 && !read_local(entry, &text, 8)) {
        return 0;
    }
    if (!read_local(text, out, (size_t)length)) {
        return 0;
    }
    out[length] = 0;
    if (!(out[0] >= 'a' && out[0] <= 'z')) {
        return 0;
    }
    for (uint64_t i = 0; i < length; i++) {
        if (!((out[i] >= 'a' && out[i] <= 'z') || (out[i] >= '0' && out[i] <= '9') || out[i] == '_')) {
            return 0;
        }
    }
    return 1;
}
static int pslot_post_index(const char *name) {
    unsigned char *table = NULL, *begin = NULL, *end = NULL;
    char here[PSLOT_POST_NAME_MAX + 1];
    if (!name || !*name || !pnat_base || !read_local(X4B(pnat_base, PSLOT_POST_NAMES), &table, 8) || !table ||
        !read_local(table + 0x40, &begin, 8) || !read_local(table + 0x48, &end, 8) || !begin || end < begin ||
        (uint64_t)(end - begin) / 32u > 4096u) {
        return 0;
    }
    for (int i = 1; begin + 32u * (size_t)i < end; i++) {
        if (pslot_post_name(i, here, sizeof(here)) && !strcmp(here, name)) {
            return i;
        }
    }
    return 0;
}

/* ---- Saved starts ---- */

/* A continued session's slot saved at a secondary post (gate.pilot_slot_start_post): its first seat is at
 * that post, untaken, as its sit-down there leaves it. Used once. */
static char pslot_start_post[PILOT_SLOTS + 1][PSLOT_POST_NAME_MAX + 1];
/* A continued session's slot 2..N saved on foot or out in its suit (pilot_start): where it starts. id: the
 * saved ID of its room, or of the ship its suit left (0: none); place: x, y, z there, then the x and z of its
 * forward axis (from the config: no client computes them). Used once. */
enum {
    PSTART_NONE,
    PSTART_FOOT,
    PSTART_SUIT
};
typedef struct {
    uint32_t kind;
    uint64_t id;
    float place[5];
    char post[PSLOT_POST_NAME_MAX + 1];
} pstart_slot; /* post: on foot, then at that post of the ship there */
static pstart_slot pstart[PILOT_SLOTS + 1];
static int phelm_board; /* players/slots/pilot_helm.h: a seat that is stood up at once */
static volatile LONG64 pslot_start_posts;
static volatile LONG64 pslot_untaken_seats;

/* ---- The seat ---- */

static int pslot_seat_ship(unsigned k, unsigned char *ship) {
    pslot_slot *s = &pslots[k];
    unsigned char *room = NULL, *parent = (unsigned char *)1, *post = NULL;
    void **vtable = NULL, *take = NULL, *release = NULL;
    int64_t index = 0;
    int position = 0;
    const int untaken = pslot_seat_untaken;
    pslot_seat_untaken = 0;
    if (!read_local(ship, &vtable, 8) || !vtable || !read_local(vtable + PSLOT_TAKE, &take, 8) ||
        take != (void *)pslot_fn.take || !read_local(vtable + PSLOT_RELEASE, &release, 8) ||
        release != (void *)pslot_fn.release) {
        return pslot_fail("ship_vtable");
    }
    int adopt = 0;
    if (!untaken && pslot_controller_has(ship, PSLOT_CONTROLLER_CLASS, NULL) != 0) {
        if (!pslot_adopt) {
            return pslot_fail("ship_controlled");
        }
        adopt = 1;
    }
    s->roomless = !read_local(ship + PSLOT_ROOM, &room, 8) || !room || !pslot_is(room, PSLOT_ROOM_CLASS);
    if (s->roomless) {
        room = ship;
    }
    if (!read_local(s->player + 0x70, &parent, 8) || parent) {
        return pslot_fail("player_parented");
    }
    if (!read_local(X4B(pnat_base, PSLOT_POST), &post, 8)) {
        return pslot_fail("post");
    }
    if (post && (!read_local(post + 0x1b0, &index, 8) || index < 0 || index >= (int64_t)PSLOT_VEC_MAX - 1)) {
        return pslot_fail("post_index");
    }
    if (!read_local(X4B(pnat_base, PSLOT_PILOT_POSITION), &position, 4) || !position) {
        return pslot_fail("pilot_position");
    }
    /* The player side of 716670's seat without the connection, Gravidar, HUD and menus. */
    memcpy(s->player + 0x6ab8, &position, 4);
    memcpy(s->player + 0x6aac, pslot_p1 + 0x6aac, 4);
    memset(s->player + 0x6ab4, 0, 4);
    memset(s->player + 0x6dd0, 0, 8);
    s->player[0x6e20] = 0;
    memset(s->vector, 0, sizeof(s->vector));
    s->post = (unsigned)index;
    s->vector[s->post] = ship;
    s->ship = ship;
    s->room = room;
    s->walk_room = NULL;
    s->controller = NULL;
    s->runtime = 0;
    read_local(ship + 8, &s->runtime, 8);
    /* The first seat's store: canonical SIM at the start; a later seat (after a death) starts from it. */
    const int again = s->first_length != 0; /* a seat after the first: a suit, the way home, a respawn */
    if (s->first_length) {
        memcpy(s->store, s->first, s->first_length);
        s->length = s->first_length;
    } else {
        if (!(s->length = pslot_store_init(s->store))) {
            return pslot_fail("store");
        }
        memcpy(s->first, s->store, s->length);
        s->first_length = s->length;
    }
    pslot_seat_player(s);
    if (!pslot_enter(k)) {
        pslot_unseat_player(s);
        return pslot_fail("seat_scope");
    }
    void *controller = NULL;
    int fault = 0;
    volatile unsigned char *flag_at = NULL;
    unsigned char flag_was = 0;
    int flag_held = 0;
    /* The take's flight control from the slot's store, not this client's input (also at every later seat). */
    if ((pslot_first_stores || again) && !adopt && !untaken) {
        unsigned char *object = NULL;
        if (read_local(X4B(pnat_base, PSLOT_TAKE_INPUT), &object, 8) && object &&
            read_local(object + PSLOT_TAKE_FLIGHT_FLAG, &flag_was, 1)) {
            const unsigned char want = *PNAT_U8(PNAT_FLIGHT) ? 1u : 0u;
            flag_at = object + PSLOT_TAKE_FLIGHT_FLAG;
            if ((flag_was != 0) != (want != 0)) {
                *flag_at = want;
                flag_held = 1;
                InterlockedIncrement64(&pslot_take_flags);
            }
        }
    }
    if (!untaken) {
        __try {
            if (!adopt) {
                ((void (*)(void *))take)(ship);
            }
            controller = pnat_fn.controller(X4B(pnat_base, PNAT_CONTROLLER_KEY));
        } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                     : EXCEPTION_CONTINUE_SEARCH) {
            fault = 1;
        }
    }
    if (flag_held) {
        *flag_at = flag_was;
    }
    void *back = NULL, *cvt = NULL;
    int ok = untaken || (!fault && controller && read_local(controller, &cvt, 8) &&
                         cvt == (void *)(X4B(pnat_base, PSLOT_VTABLE)) &&
                         read_local((unsigned char *)controller + 0x28, &back, 8) && back == ship &&
                         pslot_controller_has(ship, 0, controller) == 1);
    if (ok && !untaken) {
        s->controller = controller;
    }
    if (ok && adopt) {
        pjoin_adopted |= 1u << (k - 1);
    }
    if (ok && k == stats.slot) {
        pview_slot_player = s->player;
    }
    if (ok && !untaken) {
        pfslot_chair_seat(k); /* 716670's tail: the seat's chair activated in this scope */
    }
    if (ok) {
        phelm_seat(k); /* the NPC in the seat leaves, as beside X4's own seated player */
    }
    int left = pslot_leave(k);
    if (ok && left && !phelm_flush(k)) {
        return pslot_fail("seat_helm"); /* its signal, outside the scope */
    }
    if (!ok) {
        pslot_unseat_player(s);
    }
    if (!left) {
        return pslot_fail("seat_leave");
    }
    if (fault) {
        return pslot_fail("take_fault");
    }
    if (!ok) {
        return pslot_fail("take_controller");
    }
    /* C_k's own vtable; a seat without a take has it too, for the controller its undocking makes. */
    void **stock = (void **)(X4B(pnat_base, PSLOT_VTABLE));
    s->vt.col = stock[-1];
    s->vt.spare = NULL;
    for (unsigned i = 0; i < PSLOT_VT_SLOTS; i++) {
        if (!pslot_getter_orig[i]) {
            pslot_getter_orig[i] = stock[i];
        }
        s->vt.slots[i] = pslot_thunks[i];
    }
    s->vt.slots[6] = (void *)pslot_route6;
    s->vt.slots[7] = (void *)pslot_route7;
    s->vt.slots[10] = (void *)pslot_route10;
    s->vt.slots[33] = (void *)pslot_vf33;
    s->vt.slots[34] = (void *)pslot_vf34;
    s->vt.slots[35] = (void *)pslot_vf35;
    s->vt.slots[36] = (void *)pslot_vf36;
    s->vt.slots[49] = (void *)pslot_vf49;
    s->vt.slots[50] = (void *)pslot_vf50;
    s->vt.slots[14] = (void *)pslot_vf14;
    s->vt.slots[23] = (void *)pslot_vf23;
    s->vt.slots[51] = (void *)pslot_vf51;
    s->vt.slots[52] = (void *)pslot_vf52;
    s->vt.slots[53] = (void *)pslot_vf53; /* the docking's questions */
    s->vt.slots[22] = (void *)pslot_vf22; /* a contact of its ship */
    pslot_set_routes(s, 0);
    if (untaken) { /* no controller: the seat as the docked seat leaves it */
        s->seated = 1;
        s->released = 0;
        s->docked = 1;
        s->dock_checked = 1;
        InterlockedIncrement64(&pslot_untaken_seats);
        return 1;
    }
    if (InterlockedCompareExchangePointer((void *volatile *)controller, &s->vt.slots[0],
                                          X4B(pnat_base, PSLOT_VTABLE)) !=
        (void *)(X4B(pnat_base, PSLOT_VTABLE))) {
        return pslot_fail("controller_vtable");
    }
    s->seated = 1;
    s->released = 0;
    s->docked = 0;
    s->dock_checked = 0;
    s->at_post = 0;
    s->aboard = NULL;
    return 1;
}
/* Every seat of a slot in a ship that is docked or stored is the docked seat: no take (X4 makes no controller
 * for a docked ship's take), the controls taken at its undocking (pilot_foot_slots). Status docked_seats=. */
static int pfslot_armed;
static int pfslot_seat_docked(unsigned char *ship); /* players/on_foot/pilot_foot_slots.h */
static volatile LONG64 pslot_docked_seats;
static int pslot_seat(unsigned k) {
    pslot_slot *s = &pslots[k];
    pilot_slot *ps = &pilot_slots[k - 1];
    if (!s->player) {
        return pslot_fail("no_player");
    }
    if (!ps->resolved || !ps->object || ps->player) {
        return pslot_fail("ship_unresolved");
    }
    int post = 0;
    /* a continued session's slot saved at a secondary post: its first seat there, untaken */
    if (pslot_start_post[k][0]) {
        if (!(post = pslot_post_index(pslot_start_post[k]))) {
            return pslot_fail("start_post");
        }
        pslot_start_post[k][0] = 0;
        pslot_seat_untaken = 1;
    }
    /* saved on foot: untaken as the board's seat, stood up in the window (pilot_start) */
    const int foot = pstart[k].kind == PSTART_FOOT;
    if (foot) {
        pslot_seat_untaken = 1;
        phelm_board = 1;
    }
    if (!pslot_seat_untaken && pfslot_armed && pfslot_seat_docked(ps->object)) {
        pslot_seat_untaken = 1;
        InterlockedIncrement64(&pslot_docked_seats);
    }
    pjoin_mark(k, PJOIN_SEAT, 0);
    const int ok = pslot_seat_ship(k, ps->object);
    pjoin_mark(k, PJOIN_SEAT, 1);
    if (foot) {
        phelm_board = 0;
    }
    if (ok && post) {
        memcpy(s->player + 0x6ab8, &post, 4);
        s->at_post = post;
        InterlockedIncrement64(&pslot_start_posts);
    }
    return ok;
}

/* ---- Late seats ---- */

/* native_gate_pilot_seat_live_pose (diagnostic, off): a late seat clears both view parents of the slot's ship
 * around the take, so every client reads the ship's live pose, not a view cache a joiner does not have. The
 * seat runs at the main pass boundary: the pathing workers are not released yet. */
#define PSLOT_VIEW_SLOTS 0xe0u
static int pslot_seat_live_pose;
static volatile LONG64 pslot_seat_live_seats, pslot_seat_live_cleared;
static int pslot_seat_live(unsigned k) {
    unsigned char *o = pilot_slots[k - 1].object;
    void *parent[2] = {NULL, NULL};
    int took[2] = {0, 0};
    if (!pslot_seat_live_pose || !o) {
        return pslot_seat(k);
    }
    for (unsigned v = 0; v < 2u; v++) {
        void *volatile *at = (void *volatile *)(o + PSLOT_VIEW_SLOTS + 0x80u * v);
        if (!read_local((const void *)at, &parent[v], 8) || !parent[v]) {
            continue;
        }
        took[v] = InterlockedCompareExchangePointer(at, NULL, parent[v]) == parent[v];
        if (took[v]) {
            InterlockedIncrement64(&pslot_seat_live_cleared);
        }
    }
    const int ok = pslot_seat(k);
    for (unsigned v = 0; v < 2u; v++) {
        if (took[v]) {
            (void)InterlockedCompareExchangePointer((void *volatile *)(o + PSLOT_VIEW_SLOTS + 0x80u * v),
                                                    parent[v], NULL);
        }
    }
    InterlockedIncrement64(&pslot_seat_live_seats);
    return ok;
}
/* An absent slot (hot join) enrolled at E after take: its player at E-2, its seat at E-1, as take-2 and
 * take-1 do for the others. Its ship as the identity plan left it must still be there: one lost before
 * (AI-flown, nobody's) stops (161). */
static int pslot_enroll_late(uint64_t tick, uint64_t take) {
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (!(pslot_mask >> (k - 1) & 1u) || !pilot_slot_absent(k) || pilot_enroll[k - 1] == UINT64_MAX ||
            pilot_enroll[k - 1] <= take) {
            continue;
        }
        const uint64_t e = pilot_enroll[k - 1];
        if (tick + 2 == e && !pslots[k].player && !pslot_construct(k)) {
            return 0;
        }
        if (tick + 1 == e && !pslots[k].seated) {
            pilot_slot *ps = &pilot_slots[k - 1];
            if (!ps->resolved || !ps->object) {
                return pslot_fail("absent_ship_lost");
            }
            if (!pslot_seat_live(k)) {
                return 0; /* its body follows after the settle ticks (pfbody_guard, as after a respawn) */
            }
        }
    }
    return 1;
}
