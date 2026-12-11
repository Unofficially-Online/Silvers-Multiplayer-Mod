/* Pilot eye: client k sees slot k's cockpit from slot k's own seat, or from its own walk.
 * In the presentation scope X4's player is slot 1's: its pose is slot 1's seat and head in slot 1's room.
 * In the scope only, the player's live pose and its published poses (both view banks) become slot k's
 * seat or walk, and the HUD's anchor scene rests; every byte goes back at the scope's exit.
 * Turn on: part of native_gate_pilot_present (on by default); no switch of its own.
 * Limits: presentation only, this client only; a slot's seated head does not move (not simulated).
 * History: docs/native/history/pilot_eye.md */

#ifndef X4MP_RUST_PILOT_EYE /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * Once per tick, outside any scope, peye_update finds what to present: slot k's seat from X4's seat anchor
 * (stage 'seat'), or slot k's own first-person pose while it walks (stage 'walk'). At the scope's entry the
 * canonical player's movement controller gets a copy of its vtable whose pose slot answers that pose (live),
 * and both view banks' published pose entries point to blocks holding it (published). The HUD's anchor scene
 * publishes the identity, as at rest. At the exit every pointer goes back; one the engine replaced stays. */

/* Entry points (callers in players/slots/pilot_present.h).
 *   peye_seat, peye_fpc_pose, peye_fpc_stock   X4 functions, set by pilot_present's arming
 *   peye_update(slot)                  once per tick, frame thread, no scope open
 *   peye_enter(...), peye_enter_main(view, bank), peye_anchor_enter(p1, camera)
 *                                      pres_enter, at the scope's entry, in that order
 *   peye_leave()                       pres_leave, before the identity goes back
 *   peye_pose(self, out, time, overwrite)   called by X4: slot 6 of the copied vtable, in the scope
 *   peye_reset(), peye_status(out, size)    pilot_present's arming; a fragment of the PILOT_INPUTS row
 *   peye_seat_target(slot)             also players/camera/fpc_base.h: the seat's own target */

/* Switches and status.
 *   native_gate_pilot_present   on by default: this module is part of it
 *   Stop reason: none; a pointer the engine replaced in the scope stays the engine's (counted lost).
 *   Status: peye_status, a fragment of the present row; tools parse its keys. */

/* Parts, in include order (each needs only the ones above it):
 *   players/camera/pilot_eye/pose.h    X4's composition of poses, the identity, rigid seats, the seat delta D
 *   players/camera/pilot_eye/seat.h    the seat or the walk to present, found once per tick outside any scope
 *   players/camera/pilot_eye/scope.h   the live pose, scope entry and exit, the HUD's anchor scene
 *   players/camera/pilot_eye/status.h  reset and the status fragment */

#include "players/camera/pilot_eye/types.h"
#include "players/camera/pilot_eye/c_shared.h"

/* ---- State ---- */

static void peye_pose(void *self, float *out, double time, unsigned char overwrite);
/* X4's functions and the vtable copy: set at arming, frame thread. */
static peye_seat_fn peye_seat;
static peye_pose_fn peye_fpc_pose;
static void *peye_vt[1 + PEYE_FPC_SLOTS]; /* the column object, then the slots */
/* This tick's pose (peye_update) and the scope's blocks (frame thread). */
static __attribute__((aligned(16))) float peye_delta[16], peye_block[2][16];
static int peye_on, peye_vt_ready, peye_live, peye_published;
static int peye_seat_mode; /* slot 1 on foot: the presented pose is slot k's seat itself */
static unsigned char *peye_walk_fpc; /* slot k on foot: its FPC, whose pose is presented */
static __attribute__((aligned(16))) float peye_seat_pose[16];
static unsigned peye_bank;
static const char *peye_stage = "off";
/* 1: slot k's own seat, always (the product). The D pose would carry player 1's head movement onto client k's
 * view. 0 keeps the D pose (only the tests). */
static int peye_own_seat = 1;
static unsigned char *peye_key[4]; /* ship 1, room 1, ship k, room k of D */
/* The open scope (frame thread): the controller and the published entry of this bank. */
static unsigned char *peye_ctl, *peye_block_saved, *volatile *peye_block_at;
/* The same pose in the other bank (peye_enter_main): the one the frame thread reads between two swaps. */
static unsigned char *peye_main_saved, *volatile *peye_main_at;
static unsigned peye_main_bank;
static int peye_main_published;
static volatile LONG64 peye_main_scopes;
/* Counters of the status (interlocked). */
static volatile LONG64 peye_updates, peye_scopes, peye_poses, peye_lost, peye_other;
static unsigned peye_other_vtable;

#include "players/camera/pilot_eye/pose.h"
#include "players/camera/pilot_eye/seat.h"
#include "players/camera/pilot_eye/scope.h"
#include "players/camera/pilot_eye/status.h"
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/camera/pilot_eye/rust_check.h"
#endif
#else
#include "players/camera/pilot_eye/rust.h"
#endif
