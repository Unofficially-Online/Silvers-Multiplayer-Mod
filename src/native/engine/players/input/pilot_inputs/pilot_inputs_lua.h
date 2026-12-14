/* Pilot inputs, Lua surface: the gate.* calls of the pilot inputs (players/input/pilot_inputs.h) and
 * gate.pilot_why, every pilot module's stage. The probe arms the inputs before the first tick; the join
 * section and the bots call the rest. Two calls whose module is not settled stay here for now: the launcher's
 * early second (gate.arm_early) and another slot's container magnet (pmag_*, gate.pilot_magnet).
 * Turn on: native_gate_pilot_inputs and the pilot_* keys (defaults on).
 * History: docs/native/history/pilot_inputs_lua.md */

#ifndef X4MP_RUST_PILOT_INPUTS /* the C Lua methods; Rust: rust_lua.h */

#else
#include "players/input/pilot_inputs/rust_lua.h"
#endif
#include "players/input/pilot_inputs_kept_lua.h"
#ifndef X4MP_RUST_PILOT_INPUTS

#ifdef X4MP_RUST_SHELL_CHECK
#include "players/input/pilot_inputs/rust_check.h"
#endif
#endif
