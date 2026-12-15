/* Body pose: a new physics body's pose, and an NPC's greeting tests, read from the simulation, not the view.
 * X4 places a new body, and answers where the player or another NPC stands for a greeting, by composing each
 * link's published view-cache pose. Each client published it at other ticks, so wrecks got bodies elsewhere
 * and greetings fired on one client only. On the MoveWorker in an admitted step the gate composes from the
 * live parent chain at the frame's time instead. On in every session (Windows gate): native_gate_body_pose =
 * 'sim'. History: docs/native/history/body_pose.md */

#ifndef X4MP_RUST_BODY_POSE /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * Four calls of X4's view-cache composition (CreateBody, mining, the greeting test's player and NPC
 * branches) go through stubs to bpose_hook*. There the call becomes X4's GetTransformRelativeTo at the
 * MoveWorker's game time. X4's own call still runs into a copy, for the comparison. In 'sim' the greeting
 * test's view word test also reads the live byte. Fail closed: pins, original call bytes, a readable time. */

/* Entry points.
 *   bpose_arm(mode)                        Lua gate.body_pose(mode), UI thread, before the first step
 *   bpose_hook(), _greet(), _npc()         called by X4 through the transform stubs, any thread
 *   bpose_check()                          every gate tick (stop 181); resets the per-tick row budget
 *   bpose_restore()                        at the stop
 *   bpose_overlaps(), bpose_unpatch_copy() core/gate.c's pin view: X4's original bytes for other modules
 *   bpose_status(), bpose_row_text(i)      Lua: the BODY_POSE row; BODY_POSE_ROW rows
 * Uses path_transforms' facts and helpers (PTF_*, ptf_ref) from determinism/navigation.
 * The Lua methods are in determinism/physics/body_pose/body_pose_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_body_pose   'sim' (default) | 'observe': computes both and keeps X4's
 * Stop: BPOSE_STOP_REASON (181), a failure or a changed site.
 * Counted: outside (no admitted frame), trivial (a flag argument or a == b), other (another thread),
 * diverted, differs (the bodies this changes), per site diverted/differing, active_differs (the npc
 * site's published bit against the live byte). Rows: differing calls, calls off the MoveWorker, and a
 * greeting site's call within BPOSE_NEAR; at most 256 per tick. */

/* Parts, in include order (each needs only the ones above it):
 *   determinism/physics/body_pose/types.h    the sites, pins, modes, row kinds and the row record
 *   determinism/physics/body_pose/rows.h     the row ring
 *   determinism/physics/body_pose/compose.h  the per-call decision: the simulation's pose or X4's
 *   determinism/physics/body_pose/sites.h    stubs, call sites, their page, X4's original bytes, pins
 *   determinism/physics/body_pose/install.h  arming, the per-tick check, restore
 *   determinism/physics/body_pose/status.h   the BODY_POSE_ROW text and the BODY_POSE status row */

/* ---- Shared by the parts ---- */

#include "determinism/physics/body_pose/types.h"

/* The view word test's two byte forms, the four sites with their pins, then the state. */
static const unsigned char bpose_active_original[BPOSE_ACTIVE_SIZE] = {
        0x84, 0x38, 0x1c, 0x01, 0, 0, 0, 0, 0x01, 0};   /* [rax+rdi+0x11c], 0x10000 */
static const unsigned char bpose_active_patched[BPOSE_ACTIVE_SIZE] = {
        0x87, 0xd0, 0, 0, 0, 0, 0xff, 0, 0, 0x90};       /* [rdi+0xd0], 0xff00; nop */
/* Each site: its call's address, name, and the pins that must match before it is swapped (0 size: none). */
static const struct {
    uint32_t site;
    const char *name;
    uint32_t pin[2], pin_size[2];
    const char *pin_sha[2];
} bpose_sites[BPOSE_SITES] = {
        {BPOSE_SITE, "create", {BPOSE_CREATE, 0}, {BPOSE_CREATE_SIZE, 0}, {BPOSE_CREATE_SHA, NULL}},
        {BPOSE_GREET_SITE,
         "greet",
         {BPOSE_GREET, BPOSE_GREET_CALL},
         {BPOSE_GREET_HEAD_SIZE, BPOSE_GREET_CALL_SIZE},
         {BPOSE_GREET_HEAD_SHA, BPOSE_GREET_CALL_SHA}},
        {BPOSE_NPC_SITE,
         "npc",
         {BPOSE_GREET, BPOSE_NPC_CALL},
         {BPOSE_GREET_HEAD_SIZE, BPOSE_NPC_CALL_SIZE},
         {BPOSE_GREET_HEAD_SHA, BPOSE_NPC_CALL_SHA}},
        {BPOSE_MINING_SITE,
         "mining",
         {BPOSE_MINING_PICK, BPOSE_MINING_CALL},
         {BPOSE_MINING_PICK_SIZE, BPOSE_MINING_CALL_SIZE},
         {BPOSE_MINING_PICK_SHA, BPOSE_MINING_CALL_SHA}}};
static ptf_hier_fn bpose_hier_native; /* tests only: replaces 0x3dde10 */
static ptf_gtr_fn bpose_gtr_native; /* tests only: replaces 0x3db8a0 */
static unsigned char *bpose_test_tls; /* tests only: the calling thread's TLS block */
/* done: every site swapped (the view covers them); active_done: the view word test too */
static int bpose_mode, bpose_installed, bpose_restored, bpose_done, bpose_active_done;
static volatile LONG bpose_active;
static unsigned char *bpose_page; /* site i's stub at +0x10*i */
static const char *bpose_stage = "idle";
static volatile LONG64 bpose_calls, bpose_outside, bpose_trivial, bpose_other, bpose_diverted, bpose_differs,
        bpose_failures, bpose_rows, bpose_dropped, bpose_tick_rows, bpose_active_differs;
static volatile LONG64 bpose_site_diverted[BPOSE_SITES], bpose_site_differs[BPOSE_SITES];
static double bpose_last_time;
static bpose_row_t *bpose_ring;

#include "determinism/physics/body_pose/rows.h"
#include "determinism/physics/body_pose/compose.h"
#include "determinism/physics/body_pose/dock_contact.h"
#include "determinism/physics/body_pose/sites.h"
#include "determinism/physics/body_pose/install.h"
#include "determinism/physics/body_pose/status.h"
#else
#include "determinism/physics/body_pose/rust.h"
#endif
