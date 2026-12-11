/* Gravidar turn, types: the patch site and X4's bytes there, shared by the C module, its Rust shell and the
 * tests (determinism/scripts/radar/gravidar_turn.h). */

#ifndef LOCKSTEP_GRAVIDAR_TURN_TYPES_H
#define LOCKSTEP_GRAVIDAR_TURN_TYPES_H

/* The immediate of `shr rsi,3` in Gravidar::Run: 3 is X4's count/10, 4 is count/20, 5 is count/40. */
#define GTURN_SHIFT 0x10aefe5u
#define GTURN_AT (GTURN_SHIFT + 3u)
static const unsigned char gturn_expect[4] = {0x48, 0xc1, 0xee, 0x03};
#endif
