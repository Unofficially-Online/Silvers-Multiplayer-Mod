/* Pilot present: client k shows slot k's ship as "the player": camera, HUD, UI and sound, on its screen.
 * X4's presentation asks about its one player, slot 1's. Around each presentation entry X4's player takes
 * slot k's identity for one scope, and every byte is back before simulation code runs. Client 1 is X4's own.
 * Turn on: native_gate_pilot_present = true (session default; 'camera' leaves the HUD's anchor alone).
 * The sound parts and the walking HUD have switches of their own, all session defaults (see Switches).
 * Limits: a fault inside a scope ends presenting and stops the session (162).
 * History: docs/native/history/pilot_present.md */

/* How it works.
 * X4's own player keeps its object and takes slot k's identity for one scope: its parent is slot k's
 * cockpit room; its controlled ship, control position, view-cache parent and SIM fields are slot k's
 * player's; the image's SIM and DEVICE regions hold a copy of slot k's store. Only presentation runs
 * inside: the UI move, the render, the sound update, the camera's refill and pick. At the exit every byte
 * comes back, and a SIM write made in the scope is discarded and counted. */

/* Entry points (Lua methods in players/slots/pilot_present/pilot_present_lua.h; other callers named).
 *   pres_arm(hud)                       gate.pilot_present: UI thread, after gate.pilot_stock, before tick 1
 *   pres_pass(tick)                     pilot_native.h's pass: every tick, frame thread, before the slots'
 *   pres_restore()                      pilot_native.h's restore: at the session's stop, from any thread
 *   pres_ui_move(self)                  X4: the UI controller's VBI entry (slot 6), ours on client k
 *   pres_render_call(original, self)    render_rng.h: the render split's wrapper of VBI slot 10
 *   pres_sound_move(self)               X4: the sound update's VBI entry (slot 9), ours on client k
 *   pres_refill_call, pres_pick_call    X4: the camera's view-bank refill and pick in UniverseFrameUpdate
 *   pres_source_rule, pres_stop_own,    X4: the stubs at the sound start, the voice stop and the first play,
 *   pres_play_rule                        on any thread that starts or stops a sound
 *   pres_enter, pres_leave              presentation modules: a scope around their own call into X4
 *   pres_local_enter, pres_local_leave  pilot_stock.h, md_fullscreen.h: the same, counted as local=
 *   pres_pause, pres_resume             gate.pilot_present_pause / resume, pilot_aim.h: the probe's frame
 *   pres_plan_canon()                   pilot_foot.h, undock_screen.h: client 1's game plan, every live pass
 *   pres_plan_follow(slot)              undock_screen.h and the own pass: client k's game plan
 *   pres_anchor_home()                  pilot_death.h: the slot's ship died
 *   pres_rng_hold, pres_rng_back        presentation modules: around a call of this client's own into X4
 *   pres_site_install, _uninstall       about ten modules: a call in X4 re-pointed through the near page
 *   psnd_stub, psnd_site_install        pilot_death.h, md_fullscreen.h: a jump from inside X4 to a stub
 *   psctx_check(), psctx_armed_any()    core/gate.c: every gate tick (stop 223)
 *   pres_sound_intact, _source_intact   pilot_death.h's tick check (stop 221)
 *   pres_status(out, size)              pilot_stock.h's status: the present part of its row
 *   pres_diff_take()                    gate.pilot_present_diff: the PILOT_PRESENT_DIFF text, once */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua; each set by its Lua method before
 * gate.pilot_present).
 *   native_gate_pilot_present             true (default) | 'camera': the HUD's anchor left alone
 *   native_gate_pilot_present_walk_hud    true (default): no cockpit HUD and no radar while the slot walks
 *   native_gate_pilot_present_sound       true (default): X4's sound update in the scope
 *   native_gate_sound_source              true (default): this slot's own sounds at X4's player
 *   native_gate_sound_play_scope          true (default): a voice started outside the scope plays first in it
 *   native_gate_ship_sound_context        true (default): the own ship's sound set
 *   native_gate_player_settings_per_slot  true (default): the scope holds the slot's settings too
 * Stop reasons: PRES_STOP_REASON 162 (a fault in a scope, a site lost), PSND_STOP_REASON 221 (a sound entry
 * lost), PSCTX_STOP_REASON 223 (the play site lost, the own ship's sound set faulted). */

/* Parts, in include order (each needs only the ones above it):
 *   players/camera/pilot_eye.h          slot k's eye at its own seat (own module)
 *   players/camera/pilot_walk_camera.h  a walking slot's camera (own module)
 *   players/camera/pilot_hud_zone.h     the HUD's objects around this client's slot (own module)
 *   players/slots/pilot_transit.h       a gate's cockpit effect for this client's slot (own module)
 *   pilot_present/foot.h                a walking slot's interactables, floor and inventory in the scope
 *   pilot_present/x4_needs.h            the pinned X4 code, and X4's functions taken from the image
 *   pilot_present/game_plan.h           the UI's game plan: cockpit or first person
 *   pilot_present/scope.h               the presentation scope: enter and leave
 *   pilot_present/faults.h              a fault inside a scope: what it was, everything back
 *   pilot_present/entries.h             X4's presentation calls that open the scope
 *   pilot_present/sound.h               X4's sound update in the scope
 *   pilot_present/stub.h                a stub entered by a jump from inside an X4 function (shared)
 *   pilot_present/sound_source.h        a sound's emitter, the voice stop, player 1's enemy warning
 *   pilot_present/sound_play.h          a sound's first play from this client's view
 *   pilot_present/ship_sound.h          the own ship's sound set, the tick check of stop 223
 *   pilot_present/anchor.h              the HUD's place
 *   pilot_present/lifecycle.h           sites, start, stop, the pass, arming, the restore
 *   pilot_present/status.h              the status rows */

/* ---- X4's code and data the parts use ---- */

#define PRES_STOP_REASON 162u
#define PRES_UI_ENTRY 0x2bc07d8u        /* UI::CUIController, XVbiHandler vtable 0x2bc07d0 slot 1 */
#define PRES_UI_MOVE 0xb3bad0u
#define PRES_UI_LOCK 0x70u              /* its critical section: entered at the top, left at the bottom */
#define PRES_REFILL_CALL 0x9fe573u      /* UniverseFrameUpdate: call 0x979ce0 for each listed camera */
#define PRES_REFILL 0x979ce0u
#define PRES_PICK_CALL 0x9fe5d0u        /* UniverseFrameUpdate: call 0x717ed0 with the player */
#define PRES_PICK 0x717ed0u
#define PRES_PICK_STUB 0x60u            /* on the slots' near page, after the refill's stub */
#define PRES_CLICK 0x718d50u            /* the click's pick, called at 9fe5ed */
/* its request flag: a dword, set by a click, cleared by 9fe5e3 before the call */
#define PRES_CLICK_ASKED 0x3d19b08u
/* the flag's test, its clear and the call, right after the frame pick's call */
#define PRES_CLICK_SITE 0x9fe5d5u
#define PRES_ATTENTION 0x1ecu           /* Component: attention */
#define PRES_VIEW_ATTENTION 0x118u      /* Component: its published attention, +bank*0x80 */
#define PRES_ROOM_ATTENTION 11
#define PRES_DIFF_SHIP 0xc00u
#define PRES_DIFF_ROOM 0x400u
#define PRES_UI_ANCHORS 0x8e8450u       /* Universe: connects the UI anchor to the player's cockpit room */
#define PRES_UI_ANCHOR 0x470u           /* Universe: the anchor, +0x478 the cutscene one */
#define PRES_PARENT 0x70u               /* Component */
#define PRES_VECTOR 0x308u              /* Player: controlled-object vector (begin, end, capacity) */
#define PRES_POSITION 0x6ab8u           /* Player: control position */
#define PRES_TARGET 0x6dd0u             /* Player: soft target */
#define PRES_VIEW_CACHE 0xe0u /* Component: view cache [A] at +0xe0+A*0x80, +0 the published parent */
#define PRES_VIEW_STRIDE 0x80u
/* the bank a thread with the MoveWorker's TLS flag reads (0x3de630, 0x3d91e0): the render walks */
#define PRES_VIEW_INDEX 0x38f4ee0u
/* the bank every other thread reads (0x979f0e): X4's own readers inside the scope, the HUD's */
#define PRES_MAIN_INDEX 0x38f4eb4u
#define PRES_OCCUPIED 0xb05e30u /* GetPlayerOccupiedShipID */
#define PRES_CONTROLLED 0x1e9bd0u /* GetPlayerControlledShipID */
#define PRES_ZONE 0x1a4f90u /* GetPlayerZoneID */
/* the view-cache ancestor lookup (component, out, class, 0: from the published parent) */
#define PRES_ANCESTOR 0x3d91e0u
#define PRES_STUB_OFFSET 0x40u /* on the slots' near page, after the d95180 jump */
#define PRES_CAMERA 0x3d0u /* Universe: the local camera */
#define PRES_MODE 0x868u
#define PRES_ID 8u /* Component: its runtime ID */
#define PRES_CHAIN_MAX 24u
/* The sound update and its listener (sound.h). */
#define PRES_SOUND_ENTRY 0x2caf290u /* XSfx::Base, XVbiHandler vtable 0x2caf288 slot 1 (VBI slot 9) */
#define PRES_SOUND_MOVE 0x14ea490u /* XSfx::Base::Move */
#define PRES_SOUND_MOVE_SIZE 0x1eeu
#define PRES_SOUND_MOVE_SHA "c47bb5a417ee26077e37ee59df3b27a93b6f37307cc80b9b9c794f4555ee653a"
/* U::Player (player, 0): the sound manager's listener room from the camera anchor's */
#define PRES_LISTENER 0x70bc10u
#define PRES_LISTENER_SIZE 0x2bau
#define PRES_LISTENER_SHA "617a4a7ddd2ad40af350cf847dfa5b094249460e2bc2428b819ff98f85845720"
#define PRES_SOUND_MANAGER 0x6cf15b8u /* the sound manager; +0x88 the listener's room (a component's +0x30) */
#define PRES_LISTENER_ROOM 0x88u
/* player sound: the sound update, the sound's source, pilot_death.h's ship computer */
#define PSND_STOP_REASON 221u

/* ---- State ---- */

/* The sound update: armed by gate.pilot_present_sound; X4's functions or a test's. */
static int pres_sound, pres_sound_installed;
static void (*pres_sound_original)(void *); /* X4's update (pres_use_image), or a test's */
static void (*pres_listener_fn)(void *, unsigned char); /* X4's 0x70bc10, or a test's */
/* X4's functions the scope and the entries call (pres_use_image), or a test's. */
typedef struct {
    void (*ui_move)(void *);
    void (*refill)(void *);
    void (*anchors)(void *);
    uint64_t (*occupied)(void);
    uint64_t (*controlled)(void);
    uint64_t (*zone)(void);
    void **(*ancestor)(void *, void **, int, char);
    void (*pick)(void *);
    void (*click)(void *);
} pres_fns;
static pres_fns pres_fn;
/* Arming (UI thread) and the frame thread's lifecycle. */
static int pres_armed, pres_active, pres_paused, pres_ui_installed, pres_refill_installed,
        pres_pick_installed, pres_pins_checked, pres_hud, pres_anchor_moved;
static int pres_room_attention_saved, pres_room_view_attention_saved, pres_diff_ready;
/* The other view bank, when the frame thread reads that one (pilot_eye.h peye_enter_main): the player's
 * published parent and the room's published attention there, as in the render bank. */
static unsigned char *pres_main_at, *pres_main_parent_saved;
static int pres_main_attention_saved;
static char pres_diff_text[3584];
static int pres_restored = 1;
static unsigned pres_slot;
static const char *pres_stage = "off", *pres_why = "-", *pres_refused_region = "-";
static char pres_fault_text[48], pres_fault_detail[640];
static unsigned char pres_saved[VPL_BLOCK_MAX], pres_player_saved[0x40], *pres_camera;
static unsigned char *pres_parent_saved, *pres_view_parent_saved, *pres_view_at, *pres_vector_saved[3];
static int pres_position_saved, pres_target_set;
/* Player settings per slot (player_settings.h): while armed, the scope also holds slot k's settings in X4's
 * player's fields (1 at the end of the enter, 0 at the start of the leave). */
static void (*pres_settings_hook)(int enter);
static uint64_t pres_local_target;
static volatile LONG64 pres_targets;
/* A walking slot shows no controlled ship in the scope: no cockpit HUD and no radar (walk_hud). */
static int pres_walk_hud;
static volatile LONG64 pres_walk_scopes;
/* The UI's game plan, cockpit or first person: one byte of the UI manager's presenter, which X4's own two
 * handlers set. While presenting it follows this client's own slot (game_plan.h). */
#define PRES_UI_MANAGER 0x6cf18f8u
#define PRES_PLAN_FLAG 0x6cu
#define PRES_PLAN_COCKPIT 0xb3be20u
#define PRES_PLAN_FIRSTPERSON 0xb3be90u
#define PRES_PLAN_SIZE 0x6eu
#define PRES_PLAN_COCKPIT_SHA "1510368a3704f153ee09042dbb68a600e919f3642f776895e5bf216529d59940"
#define PRES_PLAN_FIRSTPERSON_SHA "01ddbd01d92235a1efc3e5dde7db325c5602d8579a4bae116cd82b51988f0aa9"
static void (*pres_plan_fn[2])(void *); /* [0] sits, [1] on foot (tests replace them) */
static int pres_plan_state; /* 0 not set up, 1 usable, -1 left to X4 (pins or a fault) */
static int pres_plan_first = -1; /* the byte before this module's first change (put back at the stop) */
static volatile LONG64 pres_plan_changes, pres_plan_faults, pres_plan_unreadable, pres_plan_kicks;
#define PRES_PLAN_KICKS 2u /* the plan told again: at the start of presenting and once more a little later */
#define PRES_PLAN_KICK_LATER 150u
static unsigned pres_plan_kicked;
static uint64_t pres_plan_kick_due;
static unsigned char pres_site_patched[5], pres_pick_patched[5];
static uint64_t pres_started_tick, pres_asked_ship, pres_asked_controlled, pres_asked_zone;
static volatile LONG64 pres_scopes, pres_ui, pres_render, pres_local, pres_refills, pres_picks, pres_clicks,
        pres_refused, pres_refused_player, pres_faults, pres_skipped, pres_anchor_moves, pres_rng_moved;

/* ---- The thread's simulation RNG word ---- */

/* This client's own calls must not move the thread's simulation stream. */
static uint64_t *pres_rng_hold(uint64_t *word) {
    uint64_t *rng = vps_rng_word ? vps_rng_word() : NULL;
    *word = rng ? *rng : 0;
    return rng;
}
static void pres_rng_back(uint64_t *rng, uint64_t word) {
    if (rng && *rng != word) {
        InterlockedIncrement64(&pres_rng_moved);
        *rng = word;
    }
}

/* ---- Modules that run inside the scope (own modules) ---- */

#include "players/camera/pilot_eye.h"
#include "players/camera/pilot_walk_camera.h" /* a walking slot's camera without slot 1's seated chain */
#include "players/camera/pilot_hud_zone.h" /* the HUD's objects around this client's slot (its zone) */
#include "players/slots/pilot_transit.h" /* this client's slot through a gate: X4's cockpit effect */

/* ---- Parts ---- */

#include "players/slots/pilot_present/foot.h"
#include "players/slots/pilot_present/x4_needs.h"
#include "players/slots/pilot_present/game_plan.h"
#include "players/slots/pilot_present/scope.h"
#include "players/slots/pilot_present/faults.h"
#include "players/slots/pilot_present/entries.h"
#include "players/slots/pilot_present/sound.h"
#include "players/slots/pilot_present/stub.h"
#include "players/slots/pilot_present/sound_source.h"
#include "players/slots/pilot_present/sound_play.h"
#include "players/slots/pilot_present/ship_sound.h"
#include "players/slots/pilot_present/anchor.h"
#include "players/slots/pilot_present/lifecycle.h"
#include "players/slots/pilot_present/status.h"
