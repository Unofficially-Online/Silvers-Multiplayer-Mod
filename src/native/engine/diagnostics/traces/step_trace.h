/* Step trace: the Linear flight model's step for up to four watched ships, and the calls that feed it.
 * Built to find where a Windows and a Linux client part inside one ship's flight step, call by call.
 * For each watched step it keeps the model, the Agent and its pose banks before and after; with the chain on,
 * the attitude math, the path spline, the formation target, the path points, SetTarget and the AI positions.
 * Turn on: native_gate_step_trace = {saved IDs} and native_gate_step_trace_ticks = N (diagnostic, off);
 * native_gate_step_chain adds the inner calls. Needs native_gate_world_identities.
 * Limits: 512 records; ticks 1..N, or the 60 ending at N above 600; read only; X4's calls run once.
 * History: docs/native/history/step_trace.md (with the word layout of every record part) */

/* How it works.
 * The Linear model's step slot is swapped to st_step, which calls the step it replaced and keeps a record
 * for a watched ship. The chain's call sites (diagnostics/traces/step_chain_win.h on Windows) record into
 * the record of the watched step open on their thread, or into the ship's slot, which the next step takes.
 * Nothing is written to the game; a full ring drops records (counted); the stop puts every slot back. */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in diagnostics/traces/step_trace/step_trace_lua.h.
 *   st_watch(id)             gate.step_trace(id): a saved ID to watch, before arming
 *   st_chain_want()          gate.step_chain(): the inner hooks too, before arming
 *   st_arm(ticks)            gate.step_trace_arm(N): the probe before the first tick
 *   st_restore()             at the stop: every slot and site back
 *   st_status(out, n)        gate.step_trace_status(): STEP_TRACE_ARMED and STEP_TRACE_STOP lines
 *   st_row(index, out, n)    gate.step_trace_row(n): one STEP_TRACE_ROW line, 0x100 bytes of a record
 *   st_step(...)             called by X4: the Linear model's step slot
 *   st_settarget(...)        called by X4: the Linear model's SetTarget slot
 *   st_hw_transform(...)     called by X4: the Highway's point map slot
 *   st_chain_call, st_chain_builder, st_fm_call, st_pt_begin/_end, st_pt_conversion_begin/_end,
 *   st_pt_object_call, st_hw_banking_call, st_oc_note, st_sp_value, st_sp_tr_begin/_end, st_sp_cap_begin/_end
 *                            the hooked call sites in diagnostics/traces/step_chain_win.h
 *   st_key_watched, st_watching   determinism/random/warp_rng.h: its warp watch follows the same ships */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua; all diagnostic, off).
 *   native_gate_step_trace         {saved IDs, up to four}: watch these ships' Linear steps
 *   native_gate_step_trace_ticks   N (default 3): ticks 1..N; above 600 the 60 ticks ending at N
 *   native_gate_step_chain         true: the step's inner calls (diagnostics/traces/step_chain_win.h)
 *   Status: st_status, the STEP_TRACE_ARMED and STEP_TRACE_STOP lines. */

/* Parts, in include order (each needs only the ones above it).
 * Before this file core/gate.c defines the Windows sites and offsets (ST_SLOT, ST_STEP, ...); after it come
 * the three slot swaps and diagnostics/traces/step_chain_win.h.
 *   step_trace/records.h       the record sizes and layouts, the ring, the watched IDs, the counts
 *   step_trace/chain.h         the attitude chain: thread marks, builder and approach calls
 *   step_trace/watched.h       which ship a model or Agent belongs to; per-ship slots and their lock
 *   step_trace/formation.h     the formation wingman's target
 *   step_trace/path.h          path point conversions and their parent chains
 *   step_trace/highway.h       the Highway's point map and banking
 *   step_trace/take.h          a ship's kept calls into its step record
 *   step_trace/path_sets.h     path building and pending point creation
 *   step_trace/safe_pos.h      the AI's create_position and get_safe_pos chain
 *   step_trace/set_target.h    the Linear model's SetTarget
 *   step_trace/step.h          the step hook, watch, arm, restore
 *   step_trace/rows.h          the status and the record rows */

#include "diagnostics/traces/step_trace/records.h"
#include "diagnostics/traces/step_trace/chain.h"
#include "diagnostics/traces/step_trace/watched.h"
#include "diagnostics/traces/step_trace/formation.h"
#include "diagnostics/traces/step_trace/path.h"
#include "diagnostics/traces/step_trace/highway.h"
#include "diagnostics/traces/step_trace/take.h"
#include "diagnostics/traces/step_trace/path_sets.h"
#include "diagnostics/traces/step_trace/safe_pos.h"
#include "diagnostics/traces/step_trace/set_target.h"
#include "diagnostics/traces/step_trace/step.h"
#include "diagnostics/traces/step_trace/rows.h"
