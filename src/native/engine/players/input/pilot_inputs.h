/* Pilot inputs: the base of lockstep piloting (slot ships, the window, absent and dropped slots, parking).
 * Each slot names one saved ship; every client resolves it each pass and moves it only by the records.
 * Every pilot module builds on it: the slot table, who is at a slot (hot join, relay drops), the stop reason.
 * Turn on: native_gate_pilot_inputs = true, source 'wire', delay 3, suppress_local (defaults); stop 91.
 * Limits: a slot that is not stock flies by its 28-byte record; in a session every slot is stock.
 * History: docs/native/history/pilot_inputs.md */

/* How it works.
 * The window runs from its start tick to its stop tick. From start-3 every client parks X4's local controls
 * with one share of X4's control deactivation count. A record captured at tick c applies at c+delay on every
 * client: a stock slot's through X4's own player path (pilot_native.h, pilot_stock.h), any other slot's by
 * replacing the value of the six velocity requests its ship's Steering already makes. */

/* Entry points (Lua methods in players/input/pilot_inputs/pilot_inputs_lua.h; other callers named).
 *   pilot_arm(manifest, source, ...)         gate.pilot_inputs: UI thread, before the first tick
 *   pilot_absent_arm2(mask, rejoin)          gate.pilot_absent: before the first tick
 *   pilot_handover_apply, pilot_abort_apply  gate.pilot_handover, gate.pilot_abort: the same tick everywhere
 *   pilot_absent_state, _restore             the join's state provider: the session at T, a joiner before T+1
 *   pilot_drop_note(mask, c)                 core/net/adaptive.h: a permit with the relay's drop mask
 *   pilot_slot_present, _silent, _dropped    about 15 modules: who is at a slot at a tick; also _enrolled,
 *                                            _absent, _someone
 *   pilot_reverse(saved)                     many modules: a saved ID to its runtime ID
 *   pilot_resolve(slot, find, map, player)   own pass; pilot_death, pilot_slots, join_passes, view points
 *   pilot_before_release()                   core/gate.c: main pass, frame thread, before the pathing release
 *   pilot_request(original, self, ...)       diagnostics/traces/request.h's trampoline: pathing workers
 *   pilot_owned()                            core/gate.c: every gate tick, the request entry still ours
 *   pilot_restore()                          core/gate.c: at the stop, before the request observer's restore
 *   pilot_stop_reason()                      core/gate.c and the gate methods: the stop code of a failure
 *   pilot_stage_record(slot, bytes, now)     gate.pilot_apply: UI thread, every admitted row
 *   pilot_capture(tick, out, why)            core/gate.c, gate.pilot_capture, pilot_device: UI thread
 *   pilot_controls_take, _check, _release    own pass; pilot_native's pass
 *   pilot_player_controller()                own; join_passes, join_pctl: X4's PlayerController or NULL
 *   pilot_quantize, _encode, _decode, _hex   the record codec, for the pilot modules and tests
 *   pilot_delay_for(capture)                 own_predict, pilot_native, pilot_stock: the delay of a record
 *   pilot_status, pilot_frame_text           gate.pilot_inputs_status, gate.pilot_inputs_frame
 *   pilot_pending, pilot_absent_text         gate.pilot_pending; the absent part of the status row */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_pilot_inputs          true (default): lockstep piloting
 *   native_gate_pilot_source          'wire' (default): each client captures its slot | 'script': test plan
 *   native_gate_pilot_delay           3 (default): ticks from capture to apply, 2..30
 *   native_gate_pilot_window          default: from the tick after the identity setup to tick 72000
 *   native_gate_pilot_suppress_local  true (default): X4's local controls parked
 *   native_gate_view_present          true (default): a slot nobody is at is no view point
 *   native_gate_join_in_window        set by the play overlay when a game has open slots: the joiner's resume
 *   native_gate_join .absent .rejoin  the absent and the rejoinable slots
 * Stop reason 91. pilot_stop_reason names the code of the module that failed (113, 155, 161..164, 185, 222,
 * 225, 226). */

/* Parts, in include order (each needs only the ones above it):
 *   pilot_inputs/shared.h          constants, types, state, other modules' flags and the UI replay's families
 *   pilot_inputs/presence.h        absent, rejoinable and dropped slots; who is at a slot; handover and abort
 *   pilot_inputs/join_window.h     joining inside the window: control state noted, the joiner's resume
 *   pilot_inputs/record.h          the 28-byte record: codec, test plan, limits, Steering target
 *   pilot_inputs/arm.h             manifest, config check, delay cover, arming
 *   pilot_inputs/resolve.h         a slot's saved ship to its runtime object and flight chain
 *   pilot_inputs/staging.h         records from the wire, this tick's records, own records pending
 *   pilot_inputs/controls.h        parking X4's local controls
 *   pilot_native.h                 X4's input path held for stock piloting (own module)
 *   pilot_inputs/pass.h            the pass, the Steering substitution, pins, install, restore
 *   pilot_device.h                 the device sampler (own module)
 *   pilot_inputs/capture.h         this client's capture
 *   pilot_inputs/status.h          the stop reason and the status rows
 *   players/camera/pilot_camera.h  camera follow (own module) */

#include "players/input/pilot_inputs/shared.h"
#include "players/input/pilot_inputs/presence.h"
#include "players/input/pilot_inputs/join_window.h"
#include "players/input/pilot_inputs/record.h"
#include "players/input/pilot_inputs/arm.h"
#include "players/input/pilot_inputs/resolve.h"
#include "players/input/pilot_inputs/staging.h"
#include "players/input/pilot_inputs/controls.h"
#include "players/input/pilot_native.h"
#include "players/input/pilot_inputs/pass.h"
#include "players/input/pilot_device.h"
#include "players/input/pilot_inputs/capture.h"
#include "players/input/pilot_inputs/status.h"
#include "players/camera/pilot_camera.h"
