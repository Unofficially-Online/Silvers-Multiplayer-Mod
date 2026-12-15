/* Pilot death, part: MD's events about a slot's player that X4 posts only for its own player: their pins and
 * the deferred post of the object and room events. */

/* ---- Object, room, control and teleport events ---- */

/* X4 posts these on its own player when it changes ship or room. A slot's player changes seats through our
 * own pointers, so MD heard nothing. After a seat change the pass posts the same events on P_k: object and
 * room deferred (X4's event phase), control and teleport at once inside slot k's scope, because MD takes the
 * event_player_* kind only from the universe's player. Pinned; else none.
 * Status: events=on/posted/more/unscoped. */
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_EVENT_OBJECT 0x2ba9820u /* U::ChangedObjectEvent's vtable */
#define PVEHK_EVENT_ROOM 0x2ba9938u /* U::ChangedRoomEvent's */
#define PVEHK_EVENT_SIZE 0x28u
#define PVEHK_EVENT_TELEPORT 0x2ba9858u /* U::TeleportSuccessfulEvent's */
#define PVEHK_EVENT_TELEPORT_SIZE 0x30u
#define PVEHK_EVENT_CONTROL_ON 0x2ba9040u /* U::ControlStartedEvent's */
#define PVEHK_EVENT_CONTROL_OFF 0x2ba9008u /* U::ControlStoppedEvent's */
#define PVEHK_EVENT_CLASS_SLOT (0x11d0u / 8u) /* a component's class, as the control events carry it */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: md_events.rs BUILDERS */
static const struct {
    unsigned rva, size;
    const char *sha;
} pvehk_event_builders[] = {
        {0x70e033u, 0x76u,
         "a14a1d34dc1275aed0164ad17a270f8e56dd2070ebaebed4b75a130d9c845ed6"}, /* control started */
        {0x70e4d5u, 0x76u,
         "23b6a4808c652b33071e79b329e685aa4b2deac846ae2da4592fc07a77c01e3e"}, /* control stopped */
        {0x7058e5u, 0x59u,
         "291a315822eafec3fadbdf7260f766bca1244f2685bc5db797892c176d6b5fcf"}, /* teleport successful */
        {0x705a64u, 0x11u,
         "643b0d3d441e87bb62301aa2a2da4b06ceb7aafd3388ef24713bcc54635b850a"}}; /* ...its post */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static int pvehk_events_more; /* the three above: their builders hold */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_EVENT_POST_NOW 0x99a3f0u /* EventSource::PostEvent(source, event, time, immediate) */
#define PVEHK_EVENT_POST_NOW_SIZE 807u
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: numbers.rs, a strings entry */
#define PVEHK_EVENT_POST_NOW_SHA "5ca12a5d17041238645af6d6028c718bb3714cc53e9dd6963769d51827087c0d"
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static volatile LONG64 pvehk_events_unscoped;
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* players/slots/pilot_slots.h defines them before, in every build */
static int pslot_enter(unsigned k);
static int pslot_leave(unsigned k);
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_EVENT_BUILD 0x55411du /* 0x553660: both events built and posted */
#define PVEHK_EVENT_BUILD_SIZE 0x11cu
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: numbers.rs, a strings entry */
#define PVEHK_EVENT_BUILD_SHA "65487259c1e9d0a804b3ac7d3bac2c09ab3c8f838dcb07c1bc5c33ba76335322"
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_EVENT_ALLOCATE 0x14b7140u /* SMem::Allocate(size, -, -, -, alignment) */
#define PVEHK_EVENT_POST 0x99a720u /* EventSource::PostEventDeferred(source, event, time) */
#define PVEHK_EVENT_POST_SIZE 0xedu
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: numbers.rs, a strings entry */
#define PVEHK_EVENT_POST_SHA "58b80a15cd07746aeb8e15c6b91230adeb30b3355fe80f58dc1b93b5c72925c3"
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static int pvehk_events_on;
static volatile LONG64 pvehk_events_posted;
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: callbacks.rs (the shell defines it) */
static void (*pvehk_event_test)(void *player, unsigned vtable, uint64_t was,
                                uint64_t is); /* tests: in place of the post */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (md_events.rs) */
static void pvehk_events_pins(void) {
    pvehk_events_on =
            pnat_base &&
            hash_ok(X4B(pnat_base, PVEHK_EVENT_BUILD), PVEHK_EVENT_BUILD_SIZE, PVEHK_EVENT_BUILD_SHA) &&
            hash_ok(X4B(pnat_base, PVEHK_EVENT_POST), PVEHK_EVENT_POST_SIZE, PVEHK_EVENT_POST_SHA);
    pvehk_events_more = pvehk_events_on && hash_ok(X4B(pnat_base, PVEHK_EVENT_POST_NOW),
                                                   PVEHK_EVENT_POST_NOW_SIZE, PVEHK_EVENT_POST_NOW_SHA);
    for (unsigned i = 0;
         pvehk_events_more && i < sizeof(pvehk_event_builders) / sizeof(*pvehk_event_builders); i++) {
        pvehk_events_more = hash_ok(X4B(pnat_base, pvehk_event_builders[i].rva), pvehk_event_builders[i].size,
                                    pvehk_event_builders[i].sha);
    }
}
/* One event of `size` bytes with the two words at +0x18 and +0x20 (what follows stays zero), posted on the
 * player. */
static void pvehk_event_raw(unsigned char *player, unsigned vtable, unsigned size, uint64_t first,
                            uint64_t second, double now) {
    InterlockedIncrement64(&pvehk_events_posted);
    if (pvehk_event_test) {
        pvehk_event_test(player, vtable, first, second);
        return;
    }
    __try {
        unsigned char *event = ((void *(*)(size_t, uintptr_t, uintptr_t, uintptr_t, unsigned))(
                void *)(X4B(pnat_base, PVEHK_EVENT_ALLOCATE)))(size, 0, 0, 0, 0x10);
        if (event) {
            void *vt = X4B(pnat_base, vtable);
            memset(event, 0, size);
            memcpy(event, &vt, 8);
            memcpy(event + 0x18, &first, 8);
            memcpy(event + 0x20, &second, 8);
            ((void (*)(void *, void *, double))(void *)(X4B(pnat_base, PVEHK_EVENT_POST)))(player, event,
                                                                                           now);
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        pvehk_events_on = 0;
        pvehk_events_more = 0;
    }
}
#endif
