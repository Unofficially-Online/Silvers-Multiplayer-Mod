//! Request entry: X4's velocity request entry, which the pilot inputs own in every session. Every velocity
//! request a ship's Steering step makes enters here, through thunk slot 2528; the dispatch hands it to the
//! pilot inputs when they own the entry, else to X4's own entry. Turn on: native_gate_pilot_inputs (on in
//! every session). History: docs/native/history/request.md (shared with the observer)
mod c_api;
mod entry_dispatch;
mod entry_swap;
