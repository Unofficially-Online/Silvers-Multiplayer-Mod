/* Pilot predict, Lua surface: gate.pilot_predict(mode, horizon, tau_ms), _frame(tick), _status(), _raw(slot).
 * Arms the prediction (after gate.pilot_inputs, before the first admitted tick; a rerun after a UI reload is
 * accepted), runs one prediction step per UI frame after the pilot frame, and returns its rows.
 * Turn on: native_gate_pilot_predict (excluded from sessions).
 * History: docs/native/history/pilot_predict.md */

#ifndef X4MP_RUST_PILOT_PREDICT /* the C Lua methods; Rust: rust_lua.h */

#else
#include "players/input/pilot_predict/rust_lua.h"
#endif
#include "players/input/pilot_predict_kept_lua.h"
#ifndef X4MP_RUST_PILOT_PREDICT

#ifdef X4MP_RUST_SHELL_CHECK
#include "players/input/pilot_predict/rust_check.h"
#endif
#endif
