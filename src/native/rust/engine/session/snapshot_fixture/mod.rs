//! Twelve saved ships used by the battle fixture. Validate their identities before publishing the
//! binding, then wait for the first path release to initialize flight. A joining client retains the
//! session's controller views and registers surviving agents without the session's initial writes.
//! History in docs/native/history/snapshot_fixture.md.
mod actors_verify;
mod binding_set;
mod c_api;
mod flight_set;
mod lua_export;
mod manifest_decode;
mod preparation_apply;
mod status_write;
mod types;
mod x4_needs;
