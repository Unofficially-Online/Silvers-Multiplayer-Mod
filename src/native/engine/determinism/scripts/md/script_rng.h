/* Script RNG: every AI script and MD cue draws from its own keyed stream, the same on every PC.
 * AI scripts and MD cues share one RNG word on the simulation thread, so which scripts ran, and in which
 * order, shifted every later draw. Each script entry gets a word keyed by portable inputs only, restored
 * after it.
 * Turn on: native_gate_script_rng = 'key' (every session; 'observe' records only), mask 7.
 * Limits: an owner with no portable ID is keyed by rank or not at all; failures stop the gate (82).
 * History: docs/native/history/script_rng.md */

#ifndef X4MP_RUST_SCRIPT_RNG /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * A scope saves the thread's word and sets it to lockstep_seed(domain + source, tick, owner, stream, ordinal,
 * detail); leaving restores the word, also when X4 unwinds.
 * The owner is a saved or created ID (AI) or the key of the static cue's path (MD), never a pointer.
 * An entry of the same owner inside a scope continues its stream; another owner's entry is keyed afresh.
 * An owner without a portable ID continues the stream it runs in, or with option 2 is keyed by its rank.
 * 'observe' builds the same scopes and keys without writing the word. */

/* Entry points (callers by file).
 * The gate.* methods are in determinism/scripts/md/script_rng/script_rng_lua.h.
 *   script_rng_enter(frame, source, object, program, begin, end, mode, rng)
 *   script_rng_leave(frame, entered, rng, abnormal)
 *       every script entry on the UI thread: interrupt.h (range, event), npc/npc_rng.h (exec),
 *       md/script_rng_hooks.h (cue, stack), md/script_rng_md.h (timed, wait, raise)
 *   script_rng_row(index, out, capacity)    gate.script_rng_row: one census row (native_gate_script_rng_rows)
 *   script_rng_read(source, dest, bytes)    the guarded copy, for other modules' identity reads
 *   script_rng_current                      per thread, the open frame: mission owners, guidance, find order
 *   script_rng_watch                        an optional observer (diagnostics/census/border_census.h)
 *   script_rng_guidance_frames              read by players/missions/mission_owners.h
 *   Arming, restore and the status row are in md/script_rng_hooks.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_script_rng            'key' (default) | 'observe'
 *   native_gate_script_rng_mask       7 (default): 1 AI, 2 MD, 4 boot phase 2
 *   native_gate_script_rng_unmapped   'key' (default): option 2, AI owners without a portable ID keyed by rank
 *   native_gate_script_rng_rows       diagnostic: census rows
 *   native_gate_script_rng_natural    diagnostic: option 1, rows of unkeyed outermost scopes too
 *   native_gate_script_rng_trace      diagnostic: option 4, rows of nested scopes, positions, range bounds
 *   Stop 82 (core/gate.c): script_rng_failures. */

/* Parts, in include order (each needs only the ones above it):
 *   md/script_rng/types.h     constants, enums and the records of identities, frames, rows and caches
 *   md/script_rng/state.h     the module's state
 *   md/script_rng/keys.h      keys, streams, generator steps (random/rng_steps.h) and the self-time clock
 *   md/script_rng/read.h      the guarded copy (the Linux gate has its own)
 *   md/script_rng/identity.h  who owns a scope: caches, AI contexts, MD cues (md/cue_identity.h)
 *   md/script_rng/tallies.h   per-tick ordinals, tallies and census rows
 *   md/script_rng/scope.h     entering and leaving a scope
 *   md/script_rng/rows.h      one census row as text */

#include "determinism/scripts/md/script_rng/types.h"
#include "determinism/scripts/md/script_rng/state.h"
#include "determinism/scripts/md/script_rng/keys.h"
#include "determinism/scripts/md/script_rng/read.h"
#include "determinism/scripts/md/script_rng/identity.h"
#include "determinism/scripts/md/script_rng/tallies.h"
#include "determinism/scripts/md/script_rng/scope.h"
#include "determinism/scripts/md/script_rng/rows.h"
#else
#include "determinism/scripts/md/script_rng/rust.h"
#endif
