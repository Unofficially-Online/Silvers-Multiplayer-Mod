/* Pilot foot transport, part: the module's types and constants (no variable, no function). */

/* ---- X4 code we call and patch ---- */

/* U::PerformTransporterTransitionEvent's vtable 0x2baa770, slot 2 */
#define PFTR_EVENT_DISPATCH_SLOT 0x2baa780u
#define PFTR_EVENT_DISPATCH 0x9ab1d0u
#define PFTR_EVENT_DISPATCH_SIZE 0x17au
#define PFTR_EVENT_DISPATCH_SHA "bf7d95ed023cde825c771dd4840eaaf278b6b7e2e240766105c113117e690aa8"
#define PFTR_EVENT_TARGET 0x48u
#define PFTR_HANDLER 0x3f67d0u /* U::Container::vfunc25 */
#define PFTR_HANDLER_SIZE 0x9eu
#define PFTR_HANDLER_SHA "3bf443e958a6c029e54c42dc160a697a53e74843cd9f5173a0c992b557527cec"
#define PFTR_CARRY_SITE 0x3f6822u /* its call of 0x445bf0 */
#define PFTR_CARRY 0x445bf0u
#define PFTR_END_CALLS 0x445c79u             /* end both effects before unlocking */
#define PFTR_END_CALLS_SIZE 47u
#define PFTR_END_CALLS_SHA "c34f5db582a31beb798c7999ba8ecee6a08a422290e3eb86a7e40bb9fe844dd6"
#define PFTR_DEACTIVATE 0x73b490u
#define PFTR_DEACTIVATE_SIZE 131u
#define PFTR_DEACTIVATE_SHA "0b24383a3186152b27a0748e5f5a7c5356a72b8eac56047a3c0da8ab52258099"
#define PFTR_UNLOCK 0x73b3d0u
#define PFTR_UNLOCK_SIZE 63u
#define PFTR_UNLOCK_SHA "187ff4d0b1a0bec4a03a4f9b2ca8eadf953673b68b5862a3cace2118e4eed60f"
#define PFTR_CARRY_STUB 0xf40u /* on the slots' near page, after the UI holds' (0xf00, 0xf20) */
#define PFTR_EXECUTE 0xef3bf0u
#define PFTR_EXECUTE_SIZE 0x442u
#define PFTR_EXECUTE_SHA "35f2a5c63f574bd62a6ff3f21c8974af7cece884c92b85d09abfdb3ed2273e0e"
#define PFTR_CONNECTION 0x74be30u /* (component, out PosRot, connection, time, 1, 1, NULL) */
#define PFTR_CONNECTION_SIZE 0x437u
#define PFTR_CONNECTION_SHA "28bb0f12f429c4657160213cbbfb0ca89c321fe20ab4d832f62b2f3b28718c17"
/* U::Component::GetTransformRelativeTo(component, inout PosRot, time, space, 0) */
#define PFTR_RELATIVE 0x3db8a0u
#define PFTR_RELATIVE_SIZE 0x465u
#define PFTR_RELATIVE_SHA "6e28847e1ab6eb2e206ec564645b32dee94a0fdd2eefe0884bdedad46da1ad90"
/* Noted travels kept at most; when all are taken, the oldest goes. */
#define PFTR_WAITS 8u
#define PFTR_WAIT_TICKS 900u /* a noted travel whose event never came is forgotten after this */
/* The booth snapshots (presentation/ui/menus/ui_compslot/c_kept_booth.h, status booth=): the press before and
 * after X4's export, the carry before and after it. */
enum {
    PFTR_SNAP_PRESS,
    PFTR_SNAP_PRESSED,
    PFTR_SNAP_CARRY,
    PFTR_SNAP_CARRIED,
    PFTR_SNAPS
};
typedef void *pftr_object;
typedef void (*pftr_dispatch_fn)(void *event, void *listener, void *target, double time);
typedef void (*pftr_carry_fn)(void *container, void *out, void *from, void *from_connection, void *to,
                              void *to_connection, void *entity, double time);
typedef void (*pftr_connection_fn)(void *component, float *out, void *connection, double time,
                                   unsigned char a, unsigned char b, void *c);
typedef void (*pftr_effect_fn)(pftr_object player, pftr_object component, pftr_object connection);
typedef void (*pftr_relative_fn)(void *component, float *inout, double time, void *space, unsigned char flag);
#define PFTR_DOOR_TICKS 90u /* the carry takes two seconds, bound a missing event */
/* The booth has two entries. Its effect is on the rider, but its nearby door must close in every player's door
 * pass. That pass normally copies the first player's locks, undoing a second rider's lock. Keep just the
 * identities of the two triggers X4 locked for this trip. They are compared with live records, never
 * dereferenced after the press. */
typedef struct {
    const void *component, *connection;
} pftr_door;
/* One noted travel: the slot, the target's runtime ID, the tick it was noted at, the booth doors its press
 * locked (pftr_waits). */
typedef struct {
    unsigned slot;
    uint64_t to, tick;
    pftr_door doors[2];
} pftr_wait;
