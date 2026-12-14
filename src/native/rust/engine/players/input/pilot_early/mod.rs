//! Pilot early: pilot records and UI events apply in the step their inputs arrive in: one step less delay.
//! The gate stages the stock and UI sections itself at the top of the pilot pass, so the plan's delay may be
//! k+1; a ledger hash in each record proves every client applied every input at the same step. Turn on:
//! native_gate_pilot_early (the launcher sets it in adaptive sessions; X4LS_PILOT_EARLY=0 turns it off;
//! protocol 5 only). Without it no byte and no step differs. History: docs/native/history/pilot_early.md
mod c_api;
mod early_arm;
mod hex_read;
mod inputs_stage;
mod ledger_note;
mod lua_export;
mod state;
mod status_write;
mod types;
