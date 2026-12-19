/* Pilot aim: every player's guns aim where that player points, with X4's aim assist, alike on every client.
 * A leased gun's MindlessShootController never aims. The vtable entries the gun asks (manual aim?, aim,
 * target, turn target, locked?) answer from the slot's recorded aim point by X4's own player rules (cone,
 * lock, lead); the aim dots and the lead marker show for this client's own guns.
 * Turn on: native_gate_pilot_aim, native_gate_pilot_aim_assist = true (defaults; need pilot_fire 'record').
 * Limits: fixed guns' convergence and turrets are not covered. History: docs/native/history/pilot_aim.md */

#ifndef X4MP_RUST_PILOT_AIM /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * Capture: the slot's own client samples where its player aims (the pick or the cursor ray, in the frame of
 * its ship) and X4's manual aim and aim assist decisions; the stock record carries them to every client.
 * Replay: Weapon::Move asks a leased gun's controller; our vtable entries answer from that tick's record.
 * Assist: the slot's target is its player's soft target; X4's own aim on it runs with our target answer.
 * Every aim folds into the fire receipt, so an aim that differs between clients parts the digest at once. */

/* Entry points (frame thread unless named).
 *   gate.pilot_aim(1, assist)     probe, UI thread, at arming after pilot_fire 'record' (lua_pilot_aim)
 *   gate.pilot_aim_script(...)    bots and replay scripts: a scripted aim for runs without people
 *   gate.pilot_aim_status()       probe: the PILOT_AIM_STATUS row
 *   paim_take(slot, aim, steer)   pilot_stock's capture: this client's slot, each capture tick
 *   paim_receipt_take()           pilot_fire: the aims' part of each tick's fire receipt
 *   paim_restore()                pilot_native: at the stop, with the other pilot hooks
 *   paim_manual_get, paim_target_get, paim_via_get, paim_locked_get, paim_aim
 *                                 X4: the Mindless vtable's slots 15, 17, 18, 34, 21 (Weapon::Move)
 *   paim_player_get, paim_reach_get, paim_target_distance_get, paim_dot_get
 *                                 X4: slots 16, 11, 13 and U::Weapon's dot (the render, the HUD)
 *   paim_config, paim_assist_target, paim_cone, paim_lock_ok, paim_dot, paim_own_slot, paim_own_gun
 *                                 pilot_aim_present: the same rules, asked quietly (paim_quiet)
 *   paim_slot_target(slot)        render_ahead: the slot's target */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_pilot_aim          default on; needs pilot_fire = 'record' and pilot_stock
 *   native_gate_pilot_aim_assist   default on; needs native_gate_pilot_aim (gate.pilot_aim(1, 1))
 *   native_gate_pilot_aim_source   default on: the cursor aims only after this PC's mouse fire, a stick, pad
 *                                  or key fire aims straight with the assist, as X4 (gate.pilot_aim(1, a, 1))
 *   native_gate_pilot_aim_own_options  default on: each player's own aim assist and "shoot at
 *                                  the cursor" (gate.pilot_stock(c, s, 1): pstk_own_option)
 *   native_gate_pilot_aim_script   test: {{from, to, x, y, z, fire, mode}, ...}, scripted aims by the probe
 * No stop reason: a refused arm (paim_why) fails the probe's arming. Status: gate.pilot_aim_status. */

/* Parts, in include order (each needs only the ones above it):
 *   pilot_aim/types.h     X4's slots, functions, return sites, config fields; pins; types and records
 *   pilot_aim/rules.h     X4's player aim rules restated: option, config, range gate, target, cone, lock
 *   pilot_aim/receipt.h   every aim folded into the fire receipt; the cone tests near its edge
 *   pilot_aim/replay.h    the Mindless vtable's answers for a leased gun: slots 15, 17, 18, 34, 21
 *   pilot_aim/dots.h      the aim dots and the HUD's lead marker of this client's own guns
 *   pilot_aim/capture.h   this client's aim for its slot's record, and the track
 *   pilot_aim/c_kept.h    the return-address entries and the table of the entries we take (C in both builds)
 *   pilot_aim/install.h   arming, the entries in and out, the stop
 *   pilot_aim/status.h    the status row and the gate.pilot_aim calls */

#include "players/input/pilot_aim/types.h"

/* ---- State ---- */

/* Arming (UI thread, at arm and stop). */
static int paim_entry_installed[PAIM_ENTRIES], paim_pins_checked, paim_assist_on;
static const char *paim_why = "-";
/* X4's functions at the entries we take, and those the cone and the lock ask (set at arming; tests put
 * stand-ins). */
static pstk_aim_fn paim_original;
static paim_manual_fn paim_manual_original, paim_lock_original, paim_player_original, paim_dot_original;
static paim_target_fn paim_target_original, paim_via_original;
static paim_float_fn paim_reach_original, paim_distance_original;
static paim_fns paim_fn;

/* The one-call handshakes (frame thread).
 * The assist's one aim call: the slot's target for that controller.
 * The gimbal turn after one of our aims: that controller, the slot's target.
 * The dots: the controller whose X4 predicate is asked for its gun's dot right now. */
static void *paim_target, *paim_target_for;
static void *paim_turn_for, *paim_turn_target;
static void *paim_dot_for;

/* Slot 34 (the HUD): each leased gun's last aim, by slot and gun index; the controller is checked on
 * reading. */
static paim_lock_state paim_locks[PILOT_SLOTS][PFIRE_GUNS];

/* Counters and the last values of the status row (frame thread). */
static volatile LONG64 paim_dot_asks, paim_dot_shown, paim_dot_distances, paim_dot_elsewhere, paim_hud_leads;
static volatile LONG64 paim_out_of_range;
static float paim_last_distance2, paim_last_reach; /* the last gate's two sides */
static float paim_last_cosine = -2.0f, paim_last_cone, paim_last_min_distance;
static float paim_last_origin[3], paim_last_at[3]; /* the last cone test's inputs (paim_cone) */
static volatile LONG64 paim_calls, paim_aimed, paim_rest, paim_other, paim_foreign, paim_samples,
        paim_sample_failures, paim_manual_samples, paim_no_scope, paim_manual_calls, paim_manual_answers,
        paim_target_calls, paim_target_answers, paim_assist_samples, paim_assisted, paim_assist_missed,
        paim_cone_hits, paim_cone_misses, paim_cone_unread, paim_class_refused, paim_lock_refused,
        paim_config_unread, paim_via_calls, paim_via_answers, paim_lock_calls, paim_lock_answers,
        paim_tracked, paim_track_far, paim_track_fresh;
/* Per slot: manual points given, cone hits, X4's aims on the target that answered true. */
static uint64_t paim_slot_points[PILOT_SLOTS], paim_slot_cones[PILOT_SLOTS], paim_slot_locks[PILOT_SLOTS];

/* Scripted aims (UI thread): gate.pilot_aim_script's mode and point. */
static int paim_script_on;
static float paim_script_point[3];

/* 1 while pilot_aim_present asks the rules for this client's own guns: the counters and the status's last
 * values stay the simulation's, the same on every client. */
static int paim_quiet;

/* pilot_aim_present's side (presentation/render/pilot_aim_present.h): the sample shown at once, its lock
 * answer, its restore. */
static void paimp_note_sample(unsigned slot, const float aim[3], unsigned char steer);
static unsigned char paimp_locked_answer(void *controller, uintptr_t from, int *answered);
static void paimp_restore(void);

/* Test hooks. */
static unsigned (*paim_own_slot_override)(void);
static float (*paim_gun_range_override)(void *);
static paim_manual_fn paim_manual_override;
static int paim_assist_override;                              /* 1 wanted, -1 not */
static unsigned char *(*paim_target_override)(unsigned slot);
static int paim_range_override;                               /* 1 in range, -1 out */

#include "players/input/pilot_aim/rules.h"
#include "players/input/pilot_aim/receipt.h"
#include "players/input/pilot_aim/replay.h"
#include "players/input/pilot_aim/dots.h"
#include "players/input/pilot_aim/capture.h"
#include "players/input/pilot_aim/c_kept.h"
#include "players/input/pilot_aim/install.h"
#include "players/input/pilot_aim/status.h"
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/input/pilot_aim/rust_check.h"
#endif
#else
#include "players/input/pilot_aim/rust.h"
#endif
