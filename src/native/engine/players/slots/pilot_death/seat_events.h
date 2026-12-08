/* Pilot death, part: the events of a slot's seat change, posted on its player as X4 posts them on its own. */

/* ---- Posted at once ---- */

/* The same event dispatched at once inside slot k's scope (the event_player_* kind). flag: the byte at +0x28
 * of a 0x30-byte event (TeleportSuccessfulEvent's; players/slots/pilot_teleport.h). */
static unsigned char pvehk_event_test_flag; /* tests: the flag of the last post */
static void pvehk_event_now_flag(unsigned k, unsigned vtable, unsigned size, uint64_t first, uint64_t second,
                                 unsigned char flag, double now) {
    unsigned char *const player = pslots[k].player;
    if (pvehk_event_test) {
        InterlockedIncrement64(&pvehk_events_posted);
        pvehk_event_test_flag = flag;
        pvehk_event_test(player, vtable, first, second);
        return;
    }
    const int entered = pstk_scope_slot == k ? 0 : pslot_enter(k);
    if (pstk_scope_slot != k) {
        InterlockedIncrement64(&pvehk_events_unscoped);
        return;
    }
    InterlockedIncrement64(&pvehk_events_posted);
    __try {
        unsigned char *event = ((void *(*)(size_t, uintptr_t, uintptr_t, uintptr_t, unsigned))(
                void *)(X4B(pnat_base, PVEHK_EVENT_ALLOCATE)))(size, 0, 0, 0, 0x10);
        if (event) {
            void *vt = X4B(pnat_base, vtable);
            memset(event, 0, size);
            memcpy(event, &vt, 8);
            if (size >= 0x20u) {
                memcpy(event + 0x18, &first, 8);
            }
            if (size >= 0x28u) {
                memcpy(event + 0x20, &second, 8);
            }
            if (size >= 0x30u) {
                event[0x28] = flag;
            }
            pvehk_forward(k, event, now); /* the scripts nobody owns first: X4's post may free the event */
            ((void (*)(void *, void *, double, unsigned char))(void *)(X4B(pnat_base, PVEHK_EVENT_POST_NOW)))(
                    player, event, now, 1);
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        pvehk_events_more = 0;
    }
    if (entered) {
        (void)pslot_leave(k);
    }
}
static void pvehk_event_now(unsigned k, unsigned vtable, unsigned size, uint64_t first, uint64_t second,
                            double now) {
    pvehk_event_now_flag(k, vtable, size, first, second, 0, now);
}

/* ---- A seat change ---- */

/* An object or room change, deferred; nothing when nothing changed. */
static void pvehk_event_post(unsigned char *player, unsigned vtable, uint64_t was, uint64_t is, double now) {
    if (!was || !is || was == is) {
        return;
    }
    pvehk_event_raw(player, vtable, PVEHK_EVENT_SIZE, was, is, now);
}
/* A component's ID and class as a control event carries them (0 and 0x79 for none, as X4 writes them). */
static void pvehk_control_of(unsigned char *object, uint64_t *id, unsigned *cls) {
    void **vtable = NULL;
    *id = 0;
    *cls = 0x79u;
    if (!object || !read_local(object + 8, id, 8) || !*id || pvehk_event_test) {
        return;
    }
    __try {
        if (read_local(object, &vtable, 8) && vtable) {
            *cls = ((unsigned (*)(void *))vtable[PVEHK_EVENT_CLASS_SLOT])(object);
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        *cls = 0x79u;
    }
}
/* Slot k's player took (started) or left the controls of the object with that ID and class. */
static void pvehk_control_id(unsigned k, int started, uint64_t id, unsigned cls) {
    double now = 0;
    if ((!pvehk_events_more && !pvehk_event_test) || k < 2 || k > PILOT_SLOTS || !pslots[k].player || !id ||
        !pnat_fn.time || !pnat_fn.time(&now)) {
        return;
    }
    pvehk_event_now(k, started ? PVEHK_EVENT_CONTROL_ON : PVEHK_EVENT_CONTROL_OFF, PVEHK_EVENT_SIZE, id, cls,
                    now);
}
/* ...of the ship its seat is in now. */
static void pvehk_control(unsigned k, int started) {
    uint64_t id = 0;
    unsigned cls = 0x79u;
    if (k < 2 || k > PILOT_SLOTS || !pslots[k].seated) {
        return;
    }
    pvehk_control_of(pslots[k].ship, &id, &cls);
    pvehk_control_id(k, started, id, cls);
}
/* The IDs of slot k's ship and cockpit room as its seat has them now (0: none). */
static void pvehk_where(unsigned k, uint64_t *object, uint64_t *room) {
    const pslot_slot *x = &pslots[k];
    *object = *room = 0;
    if (x->seated && x->ship) {
        (void)read_local(x->ship + 8, object, 8);
    }
    if (x->seated && x->room) {
        (void)read_local(x->room + 8, room, 8);
    }
}
/* After slot k's seat changed (its suit, its ship again): what MD hears of it. The object and the room, then
 * (X4's order for its own player) the teleport into the new room. */
static void pvehk_changed(unsigned k, uint64_t old_object, uint64_t old_room) {
    uint64_t object = 0, room = 0;
    double now = 0;
    if ((!pvehk_events_on && !pvehk_event_test) || !pslots[k].player || !pnat_fn.time ||
        !pnat_fn.time(&now)) {
        return;
    }
    pvehk_where(k, &object, &room);
    pvehk_event_post(pslots[k].player, PVEHK_EVENT_OBJECT, old_object, object, now);
    pvehk_event_post(pslots[k].player, PVEHK_EVENT_ROOM, old_room, room, now);
    if ((pvehk_events_more || pvehk_event_test) && old_room && room && old_room != room) {
        pvehk_event_now(k, PVEHK_EVENT_TELEPORT, PVEHK_EVENT_TELEPORT_SIZE, old_room, room, now);
    }
}
