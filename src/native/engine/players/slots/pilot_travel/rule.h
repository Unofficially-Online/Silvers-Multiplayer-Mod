/* Pilot travel, part: the state and the rule: X4's routine in slot k's scope for slot k's ship; the posts on
 * the player. */

typedef uintptr_t (*ptrv_fn)(void *ship, double duration); /* the disrupt reads xmm1; the others ignore it */
static int ptrv_armed, ptrv_installed;
static const char *ptrv_why = "-", *ptrv_check_why = "-";
static unsigned char *ptrv_page;
static unsigned char ptrv_patched[PTRV_SITES][6];
static volatile LONG64 ptrv_calls[4], ptrv_slot_calls[3], ptrv_scoped[3], ptrv_inside, ptrv_busy,
        ptrv_refused, ptrv_stops, ptrv_told, ptrv_resumed;
typedef struct {
    uint64_t tick;
    unsigned char site, slot, before, after, mode;
} ptrv_row;
static ptrv_row ptrv_rows[PTRV_ROWS];
static volatile LONG64 ptrv_row_count;
/* tests: in place of X4's routines, the slot's ship, the scope's entry and end */
static uintptr_t (*ptrv_target_test)(unsigned kind, void *ship, double duration);
static unsigned char *(*ptrv_slot_ship_test)(unsigned k);
static uintptr_t (*ptrv_post_test)(void *source, void *event, double time, unsigned char immediate);
static void (*ptrv_tell_test)(unsigned k, const unsigned char *event, double time);
static void (*ptrv_resume_test)(unsigned k); /* in place of the setter at a held travel start */
static int (*ptrv_enter_test)(unsigned k);
static void (*ptrv_leave_test)(unsigned k);
static unsigned char *ptrv_seated_ship(unsigned k) {
    if (ptrv_slot_ship_test) {
        return ptrv_slot_ship_test(k);
    }
    const pslot_slot *s = &pslots[k];
    return s->seated && s->ship ? s->ship : NULL;
}
static unsigned ptrv_slot_of(const unsigned char *ship) {
    for (unsigned k = 2; ship && k <= PILOT_SLOTS; k++) {
        if (ptrv_seated_ship(k) == ship) {
            return k;
        }
    }
    return 0;
}
static int ptrv_activity(unsigned k) {
    int activity = 0;
    const unsigned char *player = pslots[k].player;
    if (player) {
        read_local(player + UIREP_PLAYER_ACTIVITY, &activity, 4);
    }
    return activity;
}
static uintptr_t ptrv_call(unsigned i, void *ship, double duration) {
    const ptrv_site *s = &ptrv_sites[i];
    if (ptrv_target_test) {
        return ptrv_target_test(s->kind, ship, duration);
    }
    return ((ptrv_fn)(void *)(X4P(s->target)))(ship, duration);
}
/* Slot k's scope for X4's routine (as players/slots/pilot_death.h's place forward opens it): 1 opened. */
static int ptrv_enter(unsigned k) {
    if (ptrv_enter_test) {
        return ptrv_enter_test(k);
    }
    unsigned char *parent = NULL;
    if (pstk_scope_slot || pres_open || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (!read_local(pslots[k].player + 0x70, &parent, 8) || parent != pslot_at(&pslots[k])) {
        return 0; /* the scope's end would refuse it */
    }
    return pslot_enter(k);
}
static void ptrv_leave(unsigned k) {
    if (ptrv_leave_test) {
        ptrv_leave_test(k);
    } else {
        (void)pslot_leave(k);
    }
}
static void ptrv_note(unsigned i, unsigned k, int before, int after, char mode) {
    const LONG64 n = InterlockedIncrement64(&ptrv_row_count) - 1;
    ptrv_row *r = &ptrv_rows[(uint64_t)n % PTRV_ROWS];
    r->tick = stats.issued;
    r->site = (unsigned char)i;
    r->slot = (unsigned char)k;
    r->before = (unsigned char)before;
    r->after = (unsigned char)after;
    r->mode = (unsigned char)mode;
}
static uintptr_t ptrv_rule(unsigned i, unsigned char *ship, double duration) {
    const unsigned kind = ptrv_sites[i].kind;
    InterlockedIncrement64(&ptrv_calls[kind]);
    const unsigned k = ptrv_installed ? ptrv_slot_of(ship) : 0u;
    if (!k) {
        return ptrv_call(i, ship, duration);
    }
    InterlockedIncrement64(&ptrv_slot_calls[kind]);
    const int before = ptrv_activity(k);
    if (pstk_scope_slot == k) { /* its own input's replay: X4's player there is P_k already */
        InterlockedIncrement64(&ptrv_inside);
        const uintptr_t answer = ptrv_call(i, ship, duration);
        ptrv_note(i, k, before, ptrv_activity(k), 'I');
        return answer;
    }
    if (!ptrv_enter(k)) {
        InterlockedIncrement64(pstk_scope_slot ? &ptrv_busy : &ptrv_refused);
        const uintptr_t answer = ptrv_call(i, ship, duration);
        ptrv_note(i, k, before, ptrv_activity(k), pstk_scope_slot ? 'B' : 'R');
        return answer;
    }
    uintptr_t answer = 0;
    __try {
        /* a start: the adapter's travel start (U::Player's answer to the routine's own event) waits for its
         * end */
        if (kind == PTRV_KIND_START) {
            uirep_travel_defer = 1;
            uirep_travel_held = NULL;
        }
        answer = ptrv_call(i, ship, duration);
        if (kind == PTRV_KIND_START) {
            pslot_slot *const held = uirep_travel_held;
            uirep_travel_defer = 0;
            uirep_travel_held = NULL;
            /* md/modes.xml's travel start for X4's player: the drive charging or running is enough (the
             * adapter's own check asks for one that can start), then set_player_activity: the setter, the
             * ship as the last one */
            if (held && ptrv_activity(k) != UIREP_ACTIVITY_TRAVEL) {
                uint64_t id = 0;
                if (read_local(ship + UIREP_ID, &id, 8)) {
                    memcpy(held->player + UIREP_PLAYER_LAST_SHIP, &id, 8);
                }
                if (ptrv_resume_test) {
                    ptrv_resume_test(k);
                } else {
                    uirep_set_activity(held, UIREP_ACTIVITY_TRAVEL);
                }
                InterlockedIncrement64(&ptrv_resumed);
            }
        }
        /* X4's disrupt of its player's ship ends the travel activity, and the activity's end the drive; with
         * no travel activity it stops the drive itself for any other ship. */
        if (kind == PTRV_KIND_DISRUPT && before != UIREP_ACTIVITY_TRAVEL) {
            InterlockedIncrement64(&ptrv_stops);
            if (ptrv_target_test) {
                ptrv_target_test(PTRV_KIND_STOP, ship, 0.0);
            } else {
                ((ptrv_fn)(void *)(X4P(PTRV_STOP)))(ship, 0.0);
            }
        }
    } __finally {
        uirep_travel_defer = 0;
        uirep_travel_held = NULL;
        ptrv_leave(k);
    }
    InterlockedIncrement64(&ptrv_scoped[kind]);
    ptrv_note(i, k, before, ptrv_activity(k), 'S');
    return answer;
}
/* X4's post of one of those events on its player: inside slot k's scope that is P_k, and X4 delivers it to
 * P_k's own listeners only, at once (the scripts nobody owns listen on player 1's object:
 * md/notifications.xml's "Travel Mode charging", for one). After X4's post a copy goes to them as slot k's,
 * as the place forward does (players/slots/pilot_death.h pvehk_forward): only an event X4 delivered at once
 * (immediate, due before now + 0.0001 s; a later one is delivered at its time, in slot k's scope, and
 * forwarded there). */
static int ptrv_due_now(double time) {
    double now = 0.0, epsilon = 0.0001;
    if (ptrv_post_test) {
        return time <= 0.0;
    }
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    if (!slots || !slots[0] || !read_local((unsigned char *)slots[0] + 0x300, &now, 8)) {
        return 0;
    }
    read_local(X4P(PTRV_POST_EPSILON), &epsilon, 8);
    return time < now + epsilon;
}
static uintptr_t ptrv_post_rule(unsigned i, unsigned char *source, unsigned char *event, double time,
                                unsigned char immediate) {
    _Alignas(16) unsigned char copy[0x20];
    unsigned k = 0;
    const unsigned size = ptrv_sites[i].event_size;
    InterlockedIncrement64(&ptrv_calls[PTRV_KIND_POST]);
    if (ptrv_installed && event && immediate && size <= sizeof(copy) && pstk_scope_slot >= 2 &&
        pstk_scope_slot <= PILOT_SLOTS && source == pslots[pstk_scope_slot].player &&
        GetCurrentThreadId() == ui_thread && ptrv_due_now(time) && read_local(event, copy, size)) {
        k = pstk_scope_slot;
    }
    const uintptr_t answer = ptrv_post_test
                                     ? ptrv_post_test(source, event, time, immediate)
                                     : ((uintptr_t (*)(void *, void *, double, unsigned char))(
                                               void *)(X4P(PTRV_POST_NOW)))(source, event, time, immediate);
    if (k) {
        InterlockedIncrement64(&ptrv_told);
        if (ptrv_tell_test) {
            ptrv_tell_test(k, copy, time);
        } else {
            pvehk_forward(k, copy, time);
        }
    }
    return answer;
}
#define PTRV_RULE(n)                                                       \
    static uintptr_t ptrv_rule_##n(unsigned char *ship, double duration) { \
        return ptrv_rule(n, ship, duration);                               \
    }
PTRV_RULE(0)
PTRV_RULE(1)
PTRV_RULE(2)
PTRV_RULE(3)
PTRV_RULE(4)
PTRV_RULE(5)
PTRV_RULE(6)
PTRV_RULE(7)
PTRV_RULE(8)
PTRV_RULE(9)
PTRV_RULE(10)
#undef PTRV_RULE
#define PTRV_POST_RULE(n)                                                                    \
    static uintptr_t ptrv_rule_##n(unsigned char *source, unsigned char *event, double time, \
                                   unsigned char immediate) {                                \
        return ptrv_post_rule(n, source, event, time, immediate);                            \
    }
PTRV_POST_RULE(11)
PTRV_POST_RULE(12)
PTRV_POST_RULE(13)
PTRV_POST_RULE(14)
#undef PTRV_POST_RULE
static void *const ptrv_rules[PTRV_SITES] = {
        (void *)ptrv_rule_0,  (void *)ptrv_rule_1,  (void *)ptrv_rule_2,  (void *)ptrv_rule_3,
        (void *)ptrv_rule_4,  (void *)ptrv_rule_5,  (void *)ptrv_rule_6,  (void *)ptrv_rule_7,
        (void *)ptrv_rule_8,  (void *)ptrv_rule_9,  (void *)ptrv_rule_10, (void *)ptrv_rule_11,
        (void *)ptrv_rule_12, (void *)ptrv_rule_13, (void *)ptrv_rule_14};
