/* Pilot death, part: X4's due events of a slot's player, delivered inside that slot's scope
 * (determinism/scripts/event_order.h asks here), and the due events nobody on that player listens for. */

/* ---- Due events in the slot's scope ---- */

/* X4's own deferred posts on a slot's player are due at X4's event phase, outside every scope. A due event
 * whose source is a seated slot's player is delivered inside that slot's scope. A scope open already answers
 * the slot with a minus sign: nothing to leave, still forwarded. One that cannot open: delivered as before,
 * counted.
 * Status: deliver=in/out/inside/unseated. */
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static volatile LONG64 pvehk_delivered_scoped, pvehk_delivered_plain, pvehk_delivered_inside,
        pvehk_delivered_unseated;
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (deliver.rs) */
static int pvehk_deliver_enter(void *source) {
    if (!source || !pvehk_events_more) {
        return 0;
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (pslots[k].player != (unsigned char *)source) {
            continue;
        }
        if (!pslots[k].seated) {
            InterlockedIncrement64(&pvehk_delivered_unseated);
            return 0;
        }
        if (pstk_scope_slot == k) {
            InterlockedIncrement64(&pvehk_delivered_inside);
            return -(int)k;
        }
        if (pslot_enter(k)) {
            InterlockedIncrement64(&pvehk_delivered_scoped);
            return (int)k;
        }
        InterlockedIncrement64(&pvehk_delivered_plain);
        return 0;
    }
    return 0;
}
static void pvehk_deliver_leave(int scope) {
    if (scope >= 2 && scope <= (int)PILOT_SLOTS && pstk_scope_slot == (unsigned)scope) {
        (void)pslot_leave((unsigned)scope);
    }
}
static void pvehk_deliver_forward(int scope, void *event, double time) {
    const int k = scope < 0 ? -scope : scope; /* minus: the scope was open already */
    if (k >= 2 && k <= (int)PILOT_SLOTS) {
        pvehk_forward((unsigned)k, event, time);
    }
}
#endif

/* ---- Due events nobody on the player listens for ---- */

/* X4's pass over the due events (0x99bb50) drops an event whose source has no listener of its type, so the
 * forward never saw it. For a seated slot's player, when player 1's object has listeners of the type, the
 * lookup answers an entry that is not empty and has nothing behind it: X4 batches the event and the forward
 * hands it on. Installed after the event order's pin of the whole pass, and only with it.
 * Status: due=installed/batched/why. */
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_DUE_SITE 0x99bcf6u
#define PVEHK_DUE_PIN 0x99bcdfu
#define PVEHK_DUE_PIN_SIZE 0x70u
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: numbers.rs, a strings entry */
#define PVEHK_DUE_PIN_SHA "845bcac9e15b207c9195c5ed42ddcdedc028d0649d0d18d3ebd2bb8711b66851"
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_DUE_STUB 0x500u /* on the slots' near page, after the area jobs' (0x4a0, 0x4c0) */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static __declspec(align(16)) unsigned char pvehk_due_fake[0x30];
static unsigned char pvehk_due_patched[5];
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static int pvehk_due_installed;
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static const char *pvehk_due_why = "-";
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static volatile LONG64 pvehk_due_batched;
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (deliver.rs) */
static int pvehk_due_none(unsigned char *entry) {
    unsigned char *begin = NULL, *end = NULL;
    return !entry || !read_local(entry + 8, &begin, 8) || !read_local(entry + 0x10, &end, 8) || begin == end;
}
static unsigned char *pvehk_due_lookup(unsigned char *source, unsigned type, unsigned char create) {
    typedef unsigned char *(*lookup_fn)(void *, unsigned, unsigned char);
    unsigned char *const entry =
            pvehk_forward_lookup_test
                    ? pvehk_forward_lookup_test(source, type)
                    : ((lookup_fn)(void *)(X4B(pnat_base, PVEHK_FWD_LOOKUP)))(source, type, create);
    unsigned char *const first = pslot_p1;
    if (!pvehk_forward_on || !source || !first || source == first) {
        return entry;
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (pslots[k].player != source) {
            continue;
        }
        if (!pslots[k].seated || !pvehk_due_none(entry)) {
            break;
        }
        if (pvehk_due_none(
                    pvehk_forward_lookup_test
                            ? pvehk_forward_lookup_test(first, type)
                            : ((lookup_fn)(void *)(X4B(pnat_base, PVEHK_FWD_LOOKUP)))(first, type, 0))) {
            break;
        }
        void *behind = NULL, *begin = pvehk_due_fake, *end = pvehk_due_fake + 8;
        if (entry) {
            read_local(entry + 0x20, &behind, 8);
        }
        memset(pvehk_due_fake, 0, sizeof(pvehk_due_fake));
        memcpy(pvehk_due_fake + 8, &begin, 8);
        memcpy(pvehk_due_fake + 0x10, &end, 8);
        memcpy(pvehk_due_fake + 0x20, &behind, 8);
        InterlockedIncrement64(&pvehk_due_batched);
        return pvehk_due_fake;
    }
    return entry;
}
static void pvehk_due_install(void) {
    if (pvehk_due_installed) {
        return;
    }
    if (!InterlockedCompareExchange(&event_order_armed, 0, 0)) {
        pvehk_due_why = "event_order";
        return;
    }
    if (!pslot_page || !hash_ok(X4B(pnat_base, PVEHK_DUE_PIN), PVEHK_DUE_PIN_SIZE, PVEHK_DUE_PIN_SHA)) {
        pvehk_due_why = "pins";
        return;
    }
    if (!pres_site_install(PVEHK_DUE_SITE, PVEHK_FWD_LOOKUP, PVEHK_DUE_STUB, (void *)pvehk_due_lookup,
                           pvehk_due_patched)) {
        pvehk_due_why = "site";
        return;
    }
    pvehk_due_installed = 1;
    pvehk_due_why = "-";
}
static void pvehk_due_restore(void) {
    if (pvehk_due_installed && pres_site_uninstall(PVEHK_DUE_SITE, PVEHK_FWD_LOOKUP, pvehk_due_patched)) {
        pvehk_due_installed = 0;
    }
}
#endif

/* Pilot death, part: the events of a slot's seat change, posted on its player as X4 posts them on its own. */

/* ---- Posted at once ---- */

/* The same event dispatched at once inside slot k's scope (the event_player_* kind). flag: the byte at +0x28
 * of a 0x30-byte event (TeleportSuccessfulEvent's; players/slots/pilot_teleport.h). */
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static unsigned char pvehk_event_test_flag; /* tests: the flag of the last post */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (seat_events.rs) */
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
#endif
