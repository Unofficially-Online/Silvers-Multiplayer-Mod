/* Pilot death, part: a slot's player's sector, zone and cluster changes for the scripts nobody owns. */

/* ---- Place changes ---- */

/* X4 posts the sector, zone and cluster events from an object's parent change (0x6cdab0) at once on the
 * objects and entities of the moved subtree: never through the due events, and on P_k only while its body is
 * in a children table. Eight of the posts are answered. own: after X4's post on P_k a copy goes to player 1's
 * listeners nobody owns, inside slot k's scope, in place mode. body: a post on the object P_k is in while P_k
 * is in no children table is posted on P_k too, then forwarded. The forward comes after the post: a cue it
 * starts may wait for the same event. Pinned; else X4's posts.
 * Status: place=installed/seen/own/body/forwarded/unscoped/denied, place1=. */
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_PLACE_PIN 0x6cecb9u
#define PVEHK_PLACE_PIN_SIZE 0x5f4u
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: numbers.rs, a strings entry */
#define PVEHK_PLACE_PIN_SHA "12f3cd069729aa08788d49b7cb1eef39e5e05c4e8f5dbeb88b01c8fc7ddb8842"
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_PLACE_STUB 0xee0u
#define PVEHK_EVENT_SECTOR 0x2ba9b30u /* U::ChangedSectorEvent's vtable */
#define PVEHK_EVENT_ZONE 0x2ba9a88u /* U::ChangedZoneEvent's */
#define PVEHK_EVENT_CLUSTER 0x2ba9af8u /* U::ChangedClusterEvent's */
#define PVEHK_PLACE_OBJECT_CLASS 0x49u /* X4's component class 'object' (IsClass, vtable +0x11e8) */
#define PVEHK_PLACE_IS_CLASS (0x11e8u / 8u)
#define PVEHK_PLACE_UP 16u /* parents from P_k up to its object */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: state.rs */
static const unsigned pvehk_place_sites[PVEHK_PLACE_SITES] = {0x6cf155u, 0x6cf200u, 0x6cf29au, 0x6cef55u,
                                                              0x6cf000u, 0x6cf09au, 0x6cedf6u, 0x6ceea7u};
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static unsigned char pvehk_place_patched[PVEHK_PLACE_SITES][5];
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static int pvehk_place_installed;
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static volatile LONG64 pvehk_place_seen, pvehk_place_own, pvehk_place_body, pvehk_place_forwarded,
        pvehk_place_unscoped;
#endif
/* tests: in place of X4's class test, the children table's answer and the two posts */
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: callbacks.rs (the shell defines it) */
static int (*pvehk_place_object_test)(const unsigned char *component);
static int (*pvehk_place_listed_test)(const unsigned char *player);
static uintptr_t (*pvehk_place_post_test)(void *source, void *event, double time, unsigned char immediate);
static void (*pvehk_place_tell_test)(unsigned char *player, const unsigned char *event);
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (place.rs) */
/* Which place event this is (its vtable): 1 sector, 2 zone, 3 cluster; 0 another. */
static unsigned pvehk_place_kind(const unsigned char *event) {
    void *vt = NULL;
    if (!event || !read_local(event, &vt, 8) || !vt || !pnat_base) {
        return 0;
    }
    return vt == (void *)(X4B(pnat_base, PVEHK_EVENT_SECTOR))    ? 1u
           : vt == (void *)(X4B(pnat_base, PVEHK_EVENT_ZONE))    ? 2u
           : vt == (void *)(X4B(pnat_base, PVEHK_EVENT_CLUSTER)) ? 3u
                                                                 : 0u;
}
static int pvehk_place_is_object(const unsigned char *component) {
    void **vt = NULL;
    if (pvehk_place_object_test) {
        return pvehk_place_object_test(component);
    }
    if (!component || !read_local(component, &vt, 8) || !vt) {
        return 0;
    }
    return ((unsigned char (*)(const void *, unsigned))vt[PVEHK_PLACE_IS_CLASS])(
                   component, PVEHK_PLACE_OBJECT_CLASS) != 0;
}
/* The object P_k is in: the first object above it by its parent pointers (+0x70); NULL none. */
static unsigned char *pvehk_place_carrier(const unsigned char *player) {
    unsigned char *at = NULL;
    if (!player || !read_local(player + 0x70, &at, 8)) {
        return NULL;
    }
    for (unsigned up = 0; at && up < PVEHK_PLACE_UP; up++) {
        if (pvehk_place_is_object(at)) {
            return at;
        }
        if (!read_local(at + 0x70, &at, 8)) {
            return NULL;
        }
    }
    return NULL;
}
/* Slot k's scope for the forward: 1 opened here (pslot_leave after), 0 open already or none. */
static int pvehk_place_enter(unsigned k) {
    unsigned char *parent = NULL;
    if (pstk_scope_slot) {
        return 0;
    }
    if (!read_local(pslots[k].player + 0x70, &parent, 8) || parent != pslot_at(&pslots[k])) {
        return 0; /* the scope's end would refuse it */
    }
    return pslot_enter(k);
}
static void pvehk_place_forward(unsigned k, unsigned char *event, double now) {
    pvehk_place_mode = 1;
    pvehk_forward_from(k, pslot_p1, NULL, event, now);
    pvehk_place_mode = 0;
    InterlockedIncrement64(&pvehk_place_forwarded);
}
/* own: X4's post on P_k is done (pvehk_place_post); `event` is the copy taken before it. */
static void pvehk_place_own_note(unsigned k, unsigned char *event, double now) {
    InterlockedIncrement64(&pvehk_place_own);
    const int entered = pvehk_place_enter(k);
    if (pstk_scope_slot == k) {
        pvehk_place_forward(k, event, now);
    } else {
        InterlockedIncrement64(&pvehk_place_unscoped);
    }
    if (entered) {
        (void)pslot_leave(k);
    }
}
/* body: X4's post on the object P_k is in, while P_k is in no children table: the same event on P_k. */
static void pvehk_place_tell(unsigned k, const unsigned char *model, double now) {
    unsigned char *const player = pslots[k].player;
    uint64_t was = 0, is = 0;
    void *vt = NULL;
    if (!read_local(model, &vt, 8) || !read_local(model + 0x18, &was, 8) ||
        !read_local(model + 0x20, &is, 8)) {
        return;
    }
    InterlockedIncrement64(&pvehk_place_body);
    const int entered = pvehk_place_enter(k);
    __try {
        unsigned char *event =
                pvehk_place_tell_test
                        ? (unsigned char *)calloc(1, PVEHK_EVENT_SIZE)
                        : ((unsigned char *(*)(size_t, uintptr_t, uintptr_t, uintptr_t, unsigned))(
                                  void *)(X4B(pnat_base, PVEHK_EVENT_ALLOCATE)))(PVEHK_EVENT_SIZE, 0, 0, 0,
                                                                                 0x10);
        if (event) {
            _Alignas(16) unsigned char copy[PVEHK_EVENT_SIZE];
            memset(event, 0, PVEHK_EVENT_SIZE);
            memcpy(event, &vt, 8);
            memcpy(event + 0x18, &was, 8);
            memcpy(event + 0x20, &is, 8);
            memcpy(copy, event, PVEHK_EVENT_SIZE);
            if (pvehk_place_tell_test) {
                pvehk_place_tell_test(player, event);
                free(event);
            } else {
                ((void (*)(void *, void *, double, unsigned char))(
                        void *)(X4B(pnat_base, PVEHK_EVENT_POST_NOW)))(player, event, now, 1);
            }
            if (pstk_scope_slot == k) {
                pvehk_place_forward(k, copy, now);
            } else {
                InterlockedIncrement64(&pvehk_place_unscoped);
            }
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        pvehk_events_more = 0;
    }
    if (entered) {
        (void)pslot_leave(k);
    }
}
/* Before X4's post: a body post tells P_k; an own post answers its slot, with a copy of the event in `copy`
 * (forwarded after X4's post); else 0. */
static unsigned pvehk_place_note(unsigned char *source, unsigned char *event, double now,
                                 unsigned char *copy) {
    if (!pvehk_place_installed || !pvehk_forward_on || !source || !pslot_p1 ||
        GetCurrentThreadId() != ui_thread || !pvehk_place_kind(event)) {
        return 0;
    }
    InterlockedIncrement64(&pvehk_place_seen);
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (pslots[k].player == source) {
            return read_local(event, copy, PVEHK_EVENT_SIZE) ? k : 0u;
        }
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        unsigned char *const player = pslots[k].player;
        if (!player || (!pvehk_events_more && !pvehk_place_tell_test) ||
            pvehk_place_carrier(player) != source) {
            continue;
        }
        if (pvehk_place_listed_test ? pvehk_place_listed_test(player) : pslot_listed(player)) {
            continue; /* X4 posts on it itself */
        }
        pvehk_place_tell(k, event, now);
    }
    return 0;
}
#endif
/* Player 1's own place post, outside every scope on the frame thread: what it starts in the scripts nobody
 * owns is player 1's (players/missions/mission_owners.h, place trees).
 * Status: place1=posts. */
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static volatile LONG64 pvehk_place1_posts;
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (place.rs) */
static int pvehk_place1(const unsigned char *source, const unsigned char *event) {
    if (!pvehk_place_installed || !pvehk_forward_on || !source || source != pslot_p1 || pstk_scope_slot ||
        GetCurrentThreadId() != ui_thread || !pvehk_place_kind(event)) {
        return 0;
    }
    InterlockedIncrement64(&pvehk_place1_posts);
    return 1;
}
static uintptr_t pvehk_place_post(unsigned char *source, unsigned char *event, double time,
                                  unsigned char immediate) {
    _Alignas(16) unsigned char copy[PVEHK_EVENT_SIZE];
    const unsigned k = pvehk_place_note(source, event, time, copy);
    const int own1 = pvehk_place1(source, event);
    if (own1) {
        ++pvehk_place1_open;
    }
    const uintptr_t answer =
            pvehk_place_post_test
                    ? pvehk_place_post_test(source, event, time, immediate)
                    : ((uintptr_t (*)(void *, void *, double, unsigned char))(
                              void *)(X4B(pnat_base, PVEHK_EVENT_POST_NOW)))(source, event, time, immediate);
    if (own1 && pvehk_place1_open) {
        --pvehk_place1_open;
    }
    if (k) {
        pvehk_place_own_note(k, copy, time);
    }
    return answer;
}
/* With the forward armed (pvehk_forward_arm): all eight sites or none. */
static void pvehk_place_install(void) {
    if (pvehk_place_installed || !pvehk_forward_on || !pslot_page ||
        !hash_ok(X4B(pnat_base, PVEHK_PLACE_PIN), PVEHK_PLACE_PIN_SIZE, PVEHK_PLACE_PIN_SHA)) {
        return;
    }
    for (unsigned i = 0; i < PVEHK_PLACE_SITES; i++) {
        if (pres_site_install(pvehk_place_sites[i], PVEHK_EVENT_POST_NOW, PVEHK_PLACE_STUB,
                              (void *)pvehk_place_post, pvehk_place_patched[i])) {
            continue;
        }
        while (i--) {
            (void)pres_site_uninstall(pvehk_place_sites[i], PVEHK_EVENT_POST_NOW, pvehk_place_patched[i]);
        }
        return;
    }
    pvehk_place_installed = 1;
}
static void pvehk_place_restore(void) {
    if (!pvehk_place_installed) {
        return;
    }
    pvehk_place_installed = 0; /* the note does nothing from here on */
    for (unsigned i = 0; i < PVEHK_PLACE_SITES; i++) {
        if (!pres_site_uninstall(pvehk_place_sites[i], PVEHK_EVENT_POST_NOW, pvehk_place_patched[i])) {
            pvehk_place_installed = 1;
        }
    }
}
static int pvehk_place_status(char *out, size_t capacity) {
    const int n = snprintf(out, capacity, " place=%d/%lld/%lld/%lld/%lld/%lld/%lld place1=%lld",
                           pvehk_place_installed, (long long)pvehk_place_seen, (long long)pvehk_place_own,
                           (long long)pvehk_place_body, (long long)pvehk_place_forwarded,
                           (long long)pvehk_place_unscoped, (long long)pvehk_place_denied,
                           (long long)pvehk_place1_posts);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
#endif
