//! Pilot eye: client k sees slot k's cockpit from slot k's own seat, or from its own walk.
//!
//! In pilot_present's scope X4's player is slot 1's: its pose is slot 1's seat and head in slot 1's room. In the
//! scope only, the player's live pose and its published poses (both view banks) become slot k's seat or walk, and
//! the HUD's anchor scene rests; every pointer goes back at the scope's exit.
//!
//! Once per tick, outside any scope, `seat_find::update` finds what to present: slot k's seat from X4's seat
//! anchor (stage 'seat'), or slot k's own first-person pose while it walks (stage 'walk'); the D pose (slot k's
//! seat after the inverse of slot 1's) only for the tests. At the scope's entry the canonical player's movement
//! controller gets a copy of its vtable whose pose slot answers that pose (live, `pose_live`), and both view banks'
//! published pose entries point to blocks holding it (`scope_enter`). The HUD's anchor scene publishes the
//! identity, as at rest (`anchor_rest`). At the exit every pointer goes back; one the engine replaced stays
//! (counted lost, `scope_leave`).
//!
//! Turn on: part of native_gate_pilot_present (on by default); no switch of its own. Presentation only, this
//! client only. Kept C (c_shared.h, both builds): the stock vtable's pointer `peye_fpc_stock` (a `void **`).
//! History: docs/native/history/pilot_eye.md.
mod anchor_rest;
pub mod c_api;
mod pose_compose;
mod pose_live;
mod scope_enter;
mod scope_leave;
mod seat_find;
mod state;
mod status_write;
mod types;
