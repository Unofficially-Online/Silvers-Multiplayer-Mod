/* Camera anchor: one client's player camera follows another pilot slot's ship, from a chase view.
 * It was the camera for players in other sectors before X4's own camera presented each slot.
 * Each tick the camera's anchor pair becomes the slot's latched ship and its control update is held.
 * Turn on: native_gate_camera_anchor = {client, slot, back, up, orbit} or 'own'; off by default (D.EXCLUDED).
 * Limits: presentation only; a foreign rewrite fails closed, stop reason 138; the stop restores the camera.
 * History: docs/native/history/camera_anchor.md */

/* How it works.
 * Every admitted tick, after the view points latch, the camera's anchor pair is set to the slot's latched
 * ship by one 16-byte compare-and-swap, and its control update is held as camera_offset.h does. A chase
 * view also writes the camera's local pose. The render eye comes from the view bank refill, which reads the
 * mode: our stub around X4's refill call shows it mode 1 (the anchor) for that call only. Engine rewrites
 * (a warp, a view change) are taken over within a limit; a slot without a ship parks the camera. */

/* Entry points (callers in core/gate.c; the lua_* ones in camera_anchor/camera_anchor_lua.h).
 *   camfol_apply(tick, slot, back, up)  lua_camera_anchor, every admitted tick (slot 6), following client
 *   camfol_keys_set(keys)               lua_camera_anchor_keys, before the first call, with orbit
 *   camfol_refill(camera)               called by X4 through our stub: UniverseFrameUpdate's camera refill
 *   camfol_check()                      gate_tick_body, every gate tick while applied: false stops with 138
 *   camfol_restore()                    finish, at the stop: the camera's own values back
 *   camfol_status(out, size)            lua_camera_anchor_status: the CAMERA_ANCHOR status row */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_camera_anchor  test only: {client, slot, back, up, orbit} or 'own' (follow the local slot's
 *                              ship); back and up in metres, 40 and 10 by default; off by default
 * Stop reason CAMFOL_STOP_REASON; the status row's stage says why. */

/* Parts, in determinism/attention/camera_anchor/, in include order (each needs only the ones above it):
 *   bank.h    the view bank and the refill call's stub
 *   orbit.h   orbit: the key map and the turned chase pose
 *   apply.h   apply, check and restore
 *   status.h  the CAMERA_ANCHOR status row */

/* ---- X4's code and data (9.00 addresses; the build table maps later builds), and our limits ---- */

#define CAMFOL_ANCHOR X4_OFF_CAMERA_ANCHOR
#define CAMFOL_STOP_REASON 138u /* 136 engine refresh, 137 nav octree */
#define CAMFOL_LOCAL X4_OFF_CAMERA_OFFSET /* local PosRot: translation, then three rows (4 floats each) */
#define CAMFOL_CHASE_LIMIT 5000.0
#define CAMFOL_MODE X4_OFF_CAMERA_MODE /* GetOffset's base: 1 = the anchor (+0x770) */
#define CAMFOL_CHASE_MODE 1
/* g_ComponentViewCacheIndex: the published view bank */
#define CAMFOL_VIEW_INDEX X4_RVA_COMPONENT_VIEW_CACHE_INDEX
#define CAMFOL_BANK 0x2b0u
/* GetOffset's mode jump table (image-relative dwords) */
#define CAMFOL_MODE_TABLE X4_RVA_CAMERA_GET_OFFSET_MODE_TABLE
#define CAMFOL_MODE_ANCHOR 0x97a36eu /* modes 1 and 6: the anchor's transform */
#define CAMFOL_REFILL_CALL 0x9fe573u /* UniverseFrameUpdate: call 0x979ce0 for each listed camera */
#define CAMFOL_REFILL 0x979ce0u /* the camera's view bank refill (0x9799f0: GetOffset per ancestor) */
#define CAMFOL_RESET_LIMIT 30u /* resets per window */
#define CAMFOL_RESET_WINDOW 600u /* ticks */

/* ---- State (the UI thread; camfol_refill reads it on X4's frame thread while slot 6 holds the step) ---- */

static int camfol_applied, camfol_restored, camfol_chase, camfol_local_restored, camfol_patched,
        camfol_unpatched;
static unsigned char *camfol_stub; /* jump stub near the image; never freed */
static volatile LONG64 camfol_refills, camfol_refill_skips;
static uint64_t camfol_resets, camfol_reset_tick, camfol_reset_key, camfol_window_start, camfol_window_resets,
        camfol_parks;
static int camfol_parked;
static int camfol_orbit;
/* The orbit key map (virtual keys): modifier (0 none), yaw left, yaw right, pitch up, pitch down, zoom in,
 * zoom out, reset. */
enum {
    CAMFOL_KEY_MOD,
    CAMFOL_KEY_YAW_LEFT,
    CAMFOL_KEY_YAW_RIGHT,
    CAMFOL_KEY_PITCH_UP,
    CAMFOL_KEY_PITCH_DOWN,
    CAMFOL_KEY_ZOOM_IN,
    CAMFOL_KEY_ZOOM_OUT,
    CAMFOL_KEY_RESET,
    CAMFOL_KEYS
};
static int camfol_keys[CAMFOL_KEYS] = {VK_CONTROL, 'J', 'L', 'I', 'K', 'U', 'O', 'P'};
static unsigned camfol_input_fg, camfol_input_mod, camfol_input_mask;
static uint64_t camfol_taps, camfol_last_move;
static double camfol_yaw, camfol_pitch, camfol_scale = 1.0;
static uint64_t camfol_moves;
typedef SHORT(WINAPI *camfol_key_fn)(int);
static camfol_key_fn camfol_key_override; /* tests only: replaces GetAsyncKeyState */
static int camfol_foreground_override; /* tests only: 1 foreground, -1 not */
typedef void (*camfol_refill_fn)(void *);
static camfol_refill_fn camfol_refill_native; /* tests only: replaces image+0x979ce0 */
static int camfol_pins_override; /* tests only: the plain image has no pinned code */
static double camfol_back, camfol_up;
static __declspec(align(16)) float camfol_local_original[16], camfol_local_written[16];
static unsigned char *camfol_camera;
static void *camfol_original[2], *camfol_written[2];
static unsigned camfol_slot;
static uint64_t camfol_tick, camfol_calls, camfol_first, camfol_retargets, camfol_absent, camfol_key;
static volatile LONG64 camfol_failures;
static const char *camfol_stage = "idle";

#include "determinism/attention/camera_anchor/bank.h"
#include "determinism/attention/camera_anchor/orbit.h"
#include "determinism/attention/camera_anchor/apply.h"
#include "determinism/attention/camera_anchor/status.h"
