/* Pilot fire: the guns of every player's ship fire from that player's record, the same step on every PC.
 * Each gun of a slot ship's active group gets X4's Mindless shoot controller, whose trigger byte is written
 * from the record every step; X4's Weapon::Move then fires it as any AI gun. Missile launchers get the
 * controller X4's AI installs for a target.
 * Turn on: native_gate_pilot_fire = 'record' (default; 'script' fires on a schedule for runs without people).
 * Limits: a controller change on this PC alone stops the session (stop 112).
 * History: docs/native/history/pilot_fire.md */

/* How it works.
 * At the window's start the guns of each slot's active primary group are leased: each gets X4's Mindless
 * controller, the one the AI's <shoot> installs (no target, gimbals at rest). Every step, before the
 * component walk, the trigger is written from the record. A controller the simulation changed on every PC
 * is taken back; one that may differ on this PC alone (the local player's ship, a player controller class)
 * fails closed. The window's end and every stop clear the triggers that are still ours. */

/* Entry points (Lua methods in determinism/physics/hit_native/hit_native_lua.h; other callers named).
 *   pfire_arm(mode)                   gate.pilot_fire: UI thread, before the first tick; pilot_attack.h too
 *   pfire_script_mask, _stock_mask    gate.pilot_fire, gate.pilot_fire_stock (test): set at arming
 *   pfire_before_release()            core/gate.c path_release: every admitted tick, MoveWorker, after the
 *                                     pilot frame table, before slot 3; 0 stops the session (112)
 *   pfire_frame_text(out, size)       gate.pilot_fire_frame, pilot_aim.h: slot 6 of every tick, the receipt
 *   pfire_guns_text(out, size)        gate.pilot_fire_guns: the leased guns, for diagnostics
 *   pfire_status(out, size)           gate.pilot_fire_status: the PILOT_FIRE_STATUS row
 *   pfire_check()                     core/gate.c: every gate tick; a failed receipt stops the session (112)
 *   pfire_restore()                   core/gate.c: at the stop, the triggers still ours cleared
 *   pfire_end(slot ...)               pilot_death.h: a dead slot's triggers cleared
 *   pfire_find, pfire_is, pfire_under pilot_aim.h, pilot_bomb.h, pilot_attack.h, pilot_join_modules.h
 *   pfire_pins(), pfire_slot_target   pilot_aim.h: the pins hold; the slot's soft target */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_pilot_fire         'record' (default): the record's trigger | 'script': 30 of 120 ticks;
 *                                  needs native_gate_pilot_inputs, native_gate_actor_rng_all,
 *                                  native_gate_world_identities and native_gate_bullet_cadence = 'every'
 *   native_gate_pilot_fire_slots   test, 'script' only: the slots that fire
 *   native_gate_pilot_fire_stock   test: the slots whose guns keep X4's own controllers
 *   native_gate_ui_replay          its weapon family: the lease follows the active group; its missile
 *                                  family: the missiles
 * Stop reason PFIRE_STOP_REASON 112; stage= names the step that failed. */

/* Parts, in include order (each needs only the ones above it):
 *   pilot_fire/guns.h      X4 lookups, which guns, the lease, who changed a leased gun
 *   pilot_fire/missiles.h  the missile launchers at the slot's soft target
 *   pilot_fire/step.h      the trigger a slot wants, and the step at path_release
 *   pilot_fire/receipt.h   the PFIRE_1 receipt and the guns' text
 *   pilot_fire/install.h   pins, the stop, the tick check, arming
 *   pilot_fire/status.h    the status row */

/* ---- X4's code and data the parts use ---- */

#define PFIRE_WEAPON_VTABLE 0x2b68278u
#define PFIRE_MINDLESS_VTABLE 0x2b7cf68u
#define PFIRE_PLAYER_VTABLE 0x2b7d1a8u      /* U::PlayerShootController */
#define PFIRE_PLAYER_BOMB_VTABLE 0x2b7d2c8u /* U::PlayerBombLauncherShootController */
#define PFIRE_START 0x819480u
#define PFIRE_STOP 0x819680u
#define PFIRE_CONTROLLER 0x318u
#define PFIRE_FLAG 0xa0u
#define PFIRE_FIRING 0x30du
#define PFIRE_LAST_SHOT 0x310u
#define PFIRE_MAGAZINE 0x350u
#define PFIRE_RELOAD 0x81db10u          /* the lazy refill: gun, now */
#define PFIRE_GROUPS 0x638u
#define PFIRE_ACTIVE 0x668u
#define PFIRE_GUNS 16u
/* Missiles (the UI replay's missile family): the slot's secondary group and its U::MissileLauncher weapons,
 * as the group cycle 0x4e4e20 reads them. While the record's secondary trigger is held and the slot has a
 * soft target, each launcher gets the controller the AI's <shoot_at> installs (missiles.h). */
#define PFIRE_GROUPS2 0x650u
#define PFIRE_ACTIVE2 0x66cu
#define PFIRE_LAUNCHER_VTABLE 0x2b02988u  /* U::MissileLauncher */
#define PFIRE_SHOOT_AT 0x81ac60u
#define PFIRE_SOFT_TARGET 0x6dd0u
/* ui_replay.h: P_1 or slot k's P_k */
static const unsigned char *uirep_slot_player(unsigned slot);
#define PFIRE_STOP_REASON 112u
#define PFIRE_DOMAIN 0x5046495245315631ULL /* "PFIRE1V1" */
enum {
    PFIRE_OFF,
    PFIRE_RECORD,
    PFIRE_SCRIPT
};
static const struct {
    unsigned rva, size;
    const char *sha;
} pfire_pins_list[] = {
        {0x8132d0u, 5713u,
         "0b79f8f9b390ea52241a6c13375953a9f07f0603febc82958d4213fdea7fe80f"}, /* Weapon::Move */
        {0x816d20u, 4047u,
         "c8a35140a1d105611fb540f6545cb9f27b9fcfe22f078e98f547b78185ad4b00"}, /* shoot decision */
        {PFIRE_START, 0x1f7u, "6536c679336d2b92f34066a34c62bc08dbfc540d4cb69daccdaebaa6ee090194"},
        {PFIRE_STOP, 0x25cu, "a323ec4c4597f75ad11b44a7b7527c45abb9e4a960f832e59dcc5d37bd669694"},
        {PFIRE_RELOAD, 250u, "e47963e6bdc2e6a0facf04d22d94c0ae8e58b166db860fda0d9edfcb85442849"},
        {0x7e58a0u, 0xbu,
         "9dd5800bf9ca5c2937f710272b8e16835452fc2c0d6dbcbbf0ee0e796f666176"}, /* Mindless slot 14: flag != 0 */
        {0x7e58b0u, 0x9u,
         "9babe5dc4dedce743a2daf48c90b7b0f48cc6759837f769fdc1a95034b815c99"}, /* Mindless slot 31: set flag */
        {PFIRE_SHOOT_AT, 0x3fcu,
         "4fc605b1000cc534a25f8249ac9d4b468ab46cc0c8b460f4b20bc5aef8662e88"}}; /* <shoot_at>'s controller installer (missiles) */
static const struct {
    unsigned slot, target;
} pfire_vtable_slots[] = {{0x70u, 0x7e58a0u}, {0x88u, 0xa3a20u}, {0xe0u, 0x9c980u}, {0xf8u, 0x7e58b0u}};
/* The player controller classes, recognised by vtable: each pinned by slots
 * that only that class uses (PlayerShootController slots 10/11, the bomb
 * launcher's slot 14). */
static const struct {
    unsigned vtable, slot, target;
} pfire_player_slots[] = {{PFIRE_PLAYER_VTABLE, 0x50u, 0x7e5bd0u},
                          {PFIRE_PLAYER_VTABLE, 0x58u, 0x7e5be0u},
                          {PFIRE_PLAYER_BOMB_VTABLE, 0x70u, 0x7e5c20u}};
static const struct {
    unsigned vtable;
    const char *name;
} pfire_classes[] = {{PFIRE_MINDLESS_VTABLE, "mindless"},
                     {PFIRE_PLAYER_VTABLE, "player"},
                     {PFIRE_PLAYER_BOMB_VTABLE, "player_bomb"},
                     {0x2b7fcc0u, "basic"},
                     {0x2b7d088u, "large_target"},
                     {0x2b7cdf8u, "multiple"}};

/* ---- State ---- */

typedef unsigned char (*pfire_shoot_fn)(void *);
typedef unsigned char (*pfire_reload_fn)(void *, double);
static int (*pfire_now)(double *) = pnat_time_tls; /* the frame's game time, as the FFI readers pass it */
static uint64_t pfire_reload_skips;
typedef struct {
    unsigned char *object, *controller;
    uint64_t runtime;
    unsigned char flag, foreign;
} pfire_gun;
typedef struct {
    unsigned count, leased, empty;
    int32_t group;
    pfire_gun guns[PFIRE_GUNS];
} pfire_slot;
typedef struct {
    unsigned count, shooting;
    int32_t group;
    uint64_t target;
    pfire_gun launchers[PFIRE_GUNS];
} pfire_missile_slot;
typedef void (*pfire_shoot_at_fn)(void *, void *, void *, unsigned char, float, unsigned char);
/* The lease per slot: written by the MoveWorker at path_release; read by the receipt and the stop. */
static pfire_missile_slot pfire_missiles[PILOT_SLOTS];
static uint64_t pfire_missile_starts, pfire_missile_stops, pfire_missile_empty, pfire_missile_no_target;
static pfire_shoot_at_fn pfire_shoot_at_override; /* tests */
static pfire_slot pfire_slots[PILOT_SLOTS];
static int pfire_mode, pfire_armed, pfire_pins_checked, pfire_released;
static unsigned pfire_script_mask; /* PFIRE_SCRIPT: bit s-1 = slot s fires; 0 = every slot */
/* Test only (native_gate_pilot_fire_stock): bit s-1 = slot s is never leased, and its guns keep X4's own
 * controllers: a stock reference for a run with one client. Not for sessions: that trigger is no record's. */
static unsigned pfire_stock_mask;
/* The step's counters (MoveWorker); cleared= at the stop, the receipt's fields on the UI thread (slot 6). */
static uint64_t pfire_frames, pfire_tick, pfire_triggered, pfire_lease_waits, pfire_installs,
        pfire_replaced_at_lease, pfire_cleared, pfire_receipt_tick, pfire_receipt, pfire_replaced_by_sim,
        pfire_retaken, pfire_retake_waits, pfire_trigger_restored, pfire_guns_lost, pfire_let_go,
        pfire_relets, pfire_follow_taken, pfire_follow_left;
/* The last replacement seen: tick, slot (1-based), gun index, class, local. */
static uint64_t pfire_last_tick;
static unsigned pfire_last_slot, pfire_last_gun;
static int pfire_last_local;
static const char *pfire_last_class = "none";
static unsigned pfire_frame_firing;
static volatile LONG64 pfire_failures;
static const char *pfire_stage = "off";
static pilot_find_fn pfire_find_override; /* tests */

/* ---- Parts ---- */

#include "players/slots/pilot_fire/guns.h"
#include "players/slots/pilot_fire/missiles.h"
#include "players/slots/pilot_fire/step.h"
#include "players/slots/pilot_fire/receipt.h"
#include "players/slots/pilot_fire/install.h"
#include "players/slots/pilot_fire/status.h"
