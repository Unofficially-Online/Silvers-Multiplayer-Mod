/* Move RNG: station people, signal leaks and players draw on their own keyed word, and their animations
 * end by the simulation's time. A body's next animation and a signal leak's draws depended on what each
 * client shows; one extra draw moved the frame's word. Their Moves run on a word keyed by tick, portable ID
 * and class. The body clock answers X4's animation questions from the simulation's time instead.
 * On in every session: native_gate_move_rng, native_gate_body_clock, native_gate_body_clock_observe.
 * History: docs/native/history/move_rng.md */

/* How it works.
 * The Move of U::NPC and U::SignalLeak (two vtable entries) and a Player's Move (players/player_timer.h)
 * run with the thread's word set from tick, portable ID and class, and the caller's word put back after.
 * When a body's Move starts an animation, the clock notes the time and the animation's whole length.
 * Inside that body's Move, X4's three questions (active, remaining, elapsed) get the simulation's answers.
 * Plays outside a Move wait for their body's next ask; animations without a play are observed. */

/* Entry points.
 *   mrng_arm(), mrng_rows_arm()   Lua gate.move_rng(), gate.move_rng_rows(): before the first step
 *   mrng_npc(self), mrng_leak(self)   called by X4: the Move slot of U::NPC and U::SignalLeak, sim thread
 *   mrng_player(original, self, fallback)   players/player_timer.h: a Player's Move in an admitted step
 *   bclk_arm(rows, clock)         Lua gate.body_clock(), gate.body_clock_rows(); bclk_observe_on
 *                                 is set by gate.body_clock_observe()
 *   bclk_active, bclk_remaining, bclk_elapsed   called by X4: the character class's three answer slots
 *   bclk_played(self, character, motion, started, sim)   presentation/render/character_play.h, after a play
 *   mrng_restore()                core/gate.c at the stop: X4's entries back (the clock's too)
 *   mrng_status(out, capacity)    Lua gate.move_rng_status(): the MOVE_RNG row
 *   mrng_row_text, bclk_row_text  Lua gate.move_rng_row(), gate.body_clock_row(): the rows
 * Read by character_play: bclk_inside, bclk_npc, bclk_self, bclk_site (its near rule).
 * The Lua methods are in determinism/random/move_rng/move_rng_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_move_rng             default on
 *   native_gate_body_clock           default on; needs native_gate_move_rng and native_gate_character_play
 *   native_gate_body_clock_observe   default on: animations without a noted play are observed
 *   native_gate_move_rng_rows        diagnostic: MOVE_RNG_ROW per Move that drew
 *   native_gate_body_clock_rows      diagnostic: BODY_CLOCK_ROW per answer
 * No stop reason: the pins refuse the arming, and an entry someone else changed is left at the restore. */

/* Parts, in include order (each needs only the ones above it):
 *   determinism/random/move_rng/move.h         the keyed Move of NPC, SignalLeak and Player; arm; its rows
 *   determinism/random/move_rng/body_clock.h   the clock's sites and rows, notes, bodies without an ID
 *   determinism/random/move_rng/plays.h        plays outside a Move: the character map, waiting plays
 *   determinism/random/move_rng/answers.h      observation, the clock's answers, the three wrappers, arming
 *   determinism/random/move_rng/status.h       rows text, restore and status */

/* ---- Shared state ---- */

#define MRNG_ROWS 65536u
typedef struct {
    uint64_t tick, id, parent;
    uint32_t draws, site;
} mrng_row_t;
static mrng_row_t *mrng_ring;
static volatile LONG64 mrng_row_cursor;
static volatile LONG mrng_rows_on;
#define MRNG_SLOT 0x1510u /* vfunc 674: Move */
#define MRNG_DOMAIN 0x58344c4d4f564552ULL /* "X4LMOVER" */
#define MRNG_HEAD 0x40u
#define MRNG_SITES 2u
typedef void (*mrng_fn)(void *);
typedef struct {
    unsigned vtable, target;
    const char *sha, *name;
} mrng_site_t;
static const mrng_site_t mrng_sites[MRNG_SITES] = {
        {0x2b38a48u, 0x6bc420u, "89c1807783be566ad3b158bf48a3e73b4a630a4609b54cb5b4ad0aaf2333637a", "npc"},
        {0x2af7fa8u, 0x651310u, "001145f8c3df92dcd20d3a14111ba79cb6fec339d8657aaaaf85d22f404d3361", "leak"},
};

static int mrng_installed, mrng_restored;
static unsigned char mrng_swapped[MRNG_SITES];
static volatile LONG mrng_active;
/* A third kind without an entry of its own: a Player's Move (players/player_timer.h holds that entry and
 * calls mrng_player). A player's body picks its animations as an NPC's does. */
#define MRNG_KINDS 3u
#define MRNG_PLAYER 2u
static volatile LONG64 mrng_calls[MRNG_KINDS], mrng_drew[MRNG_KINDS], mrng_draws[MRNG_KINDS], mrng_unkeyed,
        mrng_foreign, mrng_unknown, mrng_failures;
static uint64_t mrng_tick = UINT64_MAX;
static uint32_t mrng_ordinal[MRNG_KINDS];
static __thread uint64_t
        mrng_fallback; /* the ID of an object without a portable one, when its caller has one for it */
static mrng_fn mrng_original_override; /* tests only */
static __thread uint64_t bclk_npc; /* body clock rows (below): the NPC whose Move runs on this thread */
static __thread uint64_t bclk_alt; /* that body's runtime key (BCLK_RUNTIME_TAG, below); 0: none */
#define BCLK_RUNTIME_TAG 0x5254000000000000ULL /* "RT": a body keyed by its runtime ID (no portable ID yet) */
#define BCLK_RUNTIME_MASK 0x0000ffffffffffffULL
static __thread int bclk_inside;
static __thread void
        *bclk_self; /* presentation/render/character_play.h's near rule: that NPC (or player) object */
static __thread unsigned bclk_site; /* its kind: 0 an NPC, MRNG_PLAYER a player */
static const char *mrng_stage = "idle";

/* ---- Parts ---- */

#include "determinism/random/move_rng/move.h"
#include "determinism/random/move_rng/body_clock.h"
#include "determinism/random/move_rng/plays.h"
#include "determinism/random/move_rng/answers.h"
#include "determinism/random/move_rng/status.h"
