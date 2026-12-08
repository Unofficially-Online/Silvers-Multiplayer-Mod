/* View scenes: a physics scene for every sector a player is in, the same on every client.
 * X4 has scene A for its own player's sector and B for its camera's; other players' sectors had none.
 * Sectors take B, C, D.. in slot order, anchored at the first player's zone; Zone slot 943 answers by sector.
 * Turn on: native_gate_view_scenes = true, with native_gate_physics_scenes; on in every session.
 * Limits: the extra scenes are never freed; a failure stops the gate with the region camera, stop reason 165.
 * History: docs/native/history/view_scenes.md */

/* How it works.
 * At the first frame scenes C, D (E.. with more slots) are made like X4's A and B. A table, kept at every
 * latch in slot order, gives each sector a view point is in (other than view point 1's, A's) one of B, C..,
 * anchored at the zone of the first view point there; a sector nobody is in gives its scene back once its
 * bodies are gone. Slot 943 of Zone and Highway answers from the table, then natively. A stays with a
 * sector another view point keeps when view point 1 leaves it (pinned), and with 'latch' X4's camera never
 * moves A's anchor. A walking character is kept in its zone's scene. */

/* Entry points (callers in determinism/attention/region_camera.h unless named).
 *   vsc_frame(tick)              rc_frame_body, every admitted frame: scenes made once, latch, anchors
 *   vsc_before_refresh(tick)     the view points' latch, before its refresh (view_before_refresh)
 *   vsc_refresh_hold()           the view points' latch (view_refresh_hold): hold until the group is in
 *   vsc_zone_scene, vsc_highway_scene   called by X4: Zone's and Highway's vtable slot 943, any thread
 *   vsc_anchor_call(scene, zone, rebase)   called by X4 through a stub: the camera's zone change
 *   vsc_step(scene, time)        called by X4 through a stub: UniverseFrameUpdate's step of B
 *   vsc_fpc_frame_stub_bytes     rc_jump_stub_bytes, at install
 *   vsc_fpc_rescene(fpc)         players/on_foot/pilot_foot_slots.h, before each walking update
 *   vsc_install, vsc_remove      rc_install_group, rc_remove_patches
 *   vsc_owned, vsc_slots_native  rc_owned, rc_arm
 *   vsc_ask_text(out, size)      lua_mpp_notice_rows (mission_owners_lua.h): the VIEW_SCENE_ASK rows
 *   vsc_anchor_latch             set by lua_view_scenes_anchor (view_scenes/view_scenes_lua.h)
 *   vsc_status(out, size)        rc_status: the scenes= part of the REGION_CAMERA row */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_view_scenes         true (default; needs native_gate_physics_scenes 'viewpoints')
 *   native_gate_view_scenes_anchor  'latch' (default): A anchored at view point 1 on the latch; 'native'
 * Stop reason 165, the region camera's, through rc_fail. */

/* Parts, in determinism/attention/view_scenes/, in include order (each needs only the ones above it):
 *   table.h    the table of scenes, kept at every latch
 *   anchor.h   the scenes' anchors, A's pin, the frame and the latch hooks
 *   rows.h     rows of X4's answers in a slot's scope (diagnostic)
 *   answer.h   slot 943's answer: the table, pinned A, lazy scenes
 *   walk.h     the walking character's scene
 *   install.h  stepping C and D, the slot swaps, install and remove
 *   status.h   the scenes= status value */

/* ---- Scenes and X4's code (9.00 addresses; the build table maps later builds) ---- */

#define VSC_ENTRIES (VIEW_MAX - 1u)   /* B and the new scenes: one per sector other than view point 1's */
_Static_assert(
        VSC_EXTRA == VSC_ENTRIES - 1u,
        "VSC_EXTRA (determinism/physics/contact.h): the new scenes C, D (always) and E..H (more than four pilot slots)");
#define VSC_GRACE 600u
#define VSC_BODIES 0x10000u
#define VSC_SCENE_A X4_RVA_PHYSICS_SCENE_MAIN
#define VSC_SCENE_B X4_RVA_PHYSICS_SCENE_CUTSCENE
#define VSC_ZONE 0x83fe70u
#define VSC_ZONE_SLOT 0x2b67df8u
#define VSC_HIGHWAY 0x5f9680u
#define VSC_HIGHWAY_SLOT 0x2b0af58u
#define VSC_CTOR 0xba090u
#define VSC_ANCHOR 0xbd410u
#define VSC_STEP X4_RVA_PHYSICS_SCENE_STEP

/* ---- State (the frame thread at the latch; slot 943's answer reads the table on X4's threads) ---- */

typedef void *(*vsc_ctor_fn)(void *, void *, uint64_t, uint32_t, uint32_t, uint32_t);
typedef void (*vsc_anchor_fn)(void *, void **, unsigned char);
typedef void (*vsc_step_fn)(void *, double);
typedef void *(*vsc_zone_fn)(void *);
typedef struct {
    char text[16];
    uint64_t size, capacity;
} vsc_name_t; /* std::string, inline */
typedef struct {
    void *scene;
    void *volatile sector;
    void *point;
    uint64_t released;
    uint32_t view;
} vsc_entry_t;
static vsc_ctor_fn vsc_ctor_native;     /* tests only: replaces 0xba090 */
static vsc_anchor_fn vsc_anchor_native; /* tests only: replaces 0xbd410 */
static vsc_step_fn vsc_step_native;     /* tests only: replaces 0xba600 */
static vsc_zone_fn vsc_zone_native, vsc_highway_native; /* tests only: replace slot 943's natives */
static vsc_entry_t vsc_entries[VSC_ENTRIES];
static volatile LONG vsc_active;
static int vsc_armed, vsc_created, vsc_installed;
static uint64_t vsc_steps, vsc_moves, vsc_rebases, vsc_assigns, vsc_releases, vsc_early, vsc_blocked_ticks,
        vsc_follows, vsc_pre;
/* Scene A while it is pinned to a sector view point 1 left (sector NULL: X4's own, with view point 1). */
static vsc_entry_t vsc_a;
static uint64_t vsc_pins, vsc_unpins, vsc_lazy, vsc_keeps, vsc_anchor_skips;
static uint64_t vsc_scoped_home, vsc_scoped_other; /* X4's answers in a slot's scope put right */
/* native_gate_view_scenes_anchor: 1 'latch' (A on the latch), 0 'native' (X4's camera call). */
static int vsc_anchor_latch = 1;
static uint64_t vsc_anchor_camera, vsc_anchor_home;
/* 'latch': A pinned at the latch, at slot 943's question; A moved at it. */
static uint64_t vsc_pins_latch, vsc_pins_ask, vsc_anchor_ask;
/* Table scenes made at X4's B / no-scene answer for a sector the table did not hold yet. */
static uint64_t vsc_lazy_b, vsc_lazy_none;
static volatile LONG64 vsc_fpc_moved, vsc_fpc_inner, vsc_fpc_none; /* vsc_fpc_rescene */
/* Which entry served each view point's sector at the last latch (-1 none), and whose view point that was. */
static int vsc_view_entry[VIEW_MAX];
static uint64_t vsc_view_id[VIEW_MAX];

#include "determinism/attention/view_scenes/table.h"
#include "determinism/attention/view_scenes/anchor.h"
#include "determinism/attention/view_scenes/rows.h"
#include "determinism/attention/view_scenes/answer.h"
#include "determinism/attention/view_scenes/walk.h"
#include "determinism/attention/view_scenes/install.h"
#include "determinism/attention/view_scenes/status.h"
