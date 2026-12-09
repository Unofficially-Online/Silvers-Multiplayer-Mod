/* FPC base, part: the seat's own target (the tests put theirs in): C-owned while the rest is in Rust,
 * because its type is pilot_slots' record. Included by the umbrella at this spot. */
static void *(*fpcb_target_of)(const pslot_slot *s) =
        peye_seat_target; /* the seat's own target (players/camera/pilot_eye.h); tests: theirs */
