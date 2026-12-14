/* Warp RNG: a warp's entry point draws from a word keyed by tick, the object's key and its ordinal.
 * When a warp's target place is taken, X4 pushes the object out along a random direction drawn from the
 * delivering thread's word, which other consumers of the pass leave per client: a ship entered a space
 * metres apart on two PCs. The WarpEvent dispatch runs on the keyed word and puts the caller's back after.
 * On in every session: native_gate_warp_rng = true (needs native_gate_world_identities).
 * Rows name the warp's poster. History: docs/native/history/warp_rng.md */

#ifndef X4MP_RUST_WARP_RNG /* the C module; Rust: src/native/rust/engine */
/* Entry points.
 *   wr_arm(mode)                Lua gate.warp_rng(mode): before the first admitted step, UI thread
 *   wr_dispatch(event, ...)     called by X4: WarpEvent's Dispatch slot, the MoveWorker in admitted steps
 *   wr_construct(...)           called by X4: the WarpEvent constructor, through its thunk, any thread
 *   wr_check()                  core/gate.c, every gate tick: 0 stops with 143
 *   wr_restore()                core/gate.c at the stop: X4's entry and constructor back
 *   wr_status(out, capacity)    Lua gate.warp_rng_status(): the WARP_RNG row
 *   wr_row(index, out, cap)     Lua gate.warp_rng_row(): one row per admitted warp
 * Uses step_trace's st_key_watched and st_watching, path_thread_class, actor_all_steps. The Linux gate
 * (linux/gate_warp_rng.h) defines WR_OWN_PLATFORM: its own entry, pins, dispatch, arming, check, restore.
 * The Lua methods are in determinism/random/warp_rng/warp_rng_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_warp_rng     true or 'split' (default): keyed | 'observe': counts and rows only
 *   native_gate_step_trace   diagnostic: its saved IDs get watch rows here
 * Stop: 143 WR_STOP_REASON, an exception through a dispatch, or the entry or a pinned block changed.
 * The arming refuses with needs, pins, ctor or entry. */

/* Parts, in include order (each needs only the ones above it):
 *   determinism/random/warp_rng/types.h      the sites, pins, limits and records (also the Rust shell's)
 *   determinism/random/warp_rng/poster.h     who posted a warp: the constructor hook and its table; ordinals
 *   determinism/random/warp_rng/watch.h      watch rows of the step trace's ships (diagnostic)
 *   determinism/random/warp_rng/dispatch.h   the keyed dispatch; install, check, restore
 *   determinism/random/warp_rng/rows.h       rows and status */

/* ---- Sites, pins, limits and records ---- */

#include "determinism/random/warp_rng/types.h"

/* ---- State ---- */

static wr_gtrt_fn wr_gtrt_override; /* tests only */
static int wr_gtrt_ok; /* GetTransformRelativeTo pinned at arming: the watched dispatch's own/up only then */
static void *volatile wr_regs[2]
        __attribute__((used)); /* the gate poster's ship and gate at its construction (wr_construct's asm) */
static wr_watch_t wr_watch_ring[WR_WATCH_RING];
static wr_frame_t wr_frames[WR_FRAMES];
static volatile LONG64 wr_watches, wr_framed;
static int wr_frame_ok; /* the poster's block pinned at arming: frames are taken only then */
static int st_key_watched(
        uint64_t key); /* diagnostics/traces/step_trace.h: a saved ID in native_gate_step_trace's list */
static int st_watching(void); /* diagnostics/traces/step_trace.h: that list is not empty */
static void wr_frame_note(const void *event, const unsigned char *transform);
static int wr_mode, wr_installed, wr_restored, wr_ctor_installed;
static volatile LONG wr_active;
static volatile LONG64 wr_calls, wr_failures, wr_rows, wr_constructed;
static uint64_t wr_attributed, wr_ctor_original_word, wr_ctor_patched_word;
static wr_poster_t wr_posters[WR_POSTERS];
static SRWLOCK wr_poster_lock = SRWLOCK_INIT;
static wr_ctor_fn wr_ctor_override; /* tests only; NULL runs the constructor through the thunk */
static uint64_t wr_admitted, wr_keyed, wr_unmapped, wr_foreign, wr_outside, wr_full, wr_drew, wr_draws,
        wr_unknown;
static uint64_t wr_tick = UINT64_MAX;
static wr_slot_t wr_slots[WR_ORDINALS];
static wr_row_t wr_ring[WR_RING];
static wr_fn wr_original_override; /* tests only; NULL runs WarpEvent::Dispatch */
static const char *wr_stage = "idle";

/* ---- Pins and ownership ---- */

#ifndef WR_OWN_PLATFORM
static int wr_pins(void) {
    return hash_ok(X4P(WR_DISPATCH), WR_DISPATCH_SIZE, WR_DISPATCH_SHA) &&
           hash_ok(X4P(WR_PLACE), WR_PLACE_SIZE, WR_PLACE_SHA) &&
           hash_ok(X4P(WR_DIRECTION), WR_DIRECTION_SIZE, WR_DIRECTION_SHA) &&
           hash_ok(X4P(WR_CTOR) + 5, WR_CTOR_SIZE - 5, WR_CTOR_TAIL_SHA);
}
static void wr_dispatch(void *event, void *listener, void *arg, double time);
static int wr_owned(void) {
    return (!wr_installed || *(void *volatile *)(X4P(WR_ENTRY)) == (void *)wr_dispatch) &&
           (!wr_ctor_installed || *(volatile uint64_t *)(X4P(WR_CTOR)) == wr_ctor_patched_word);
}
#endif

/* ---- Parts ---- */

#include "determinism/random/warp_rng/poster.h"
#include "determinism/random/warp_rng/watch.h"
#include "determinism/random/warp_rng/dispatch.h"
#include "determinism/random/warp_rng/rows.h"
#else
#include "determinism/random/warp_rng/rust.h"
#endif
