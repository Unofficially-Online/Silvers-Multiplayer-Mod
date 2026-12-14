//! Request entry: X4's velocity request entry, owned by the pilot inputs in every session: which of the Steering
//! step's six requests a call is, and the pins of the pilot inputs' install. The entry's dispatch and swap are
//! the input lane's (players/input/request_entry.h).
//! History: docs/native/history/request.md
mod c_api;
mod pins_verify;
mod sites_find;
mod thunks_emit;
