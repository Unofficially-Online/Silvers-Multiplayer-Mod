//! Texture find: X4's search for a UI texture by name starts where it found that name last.
//! Every UI element asks for its texture by path in every UI update, and X4 walks its texture table from the start
//! each time: about 0.6 ms of the simulation thread's step with no menu open. Two small stubs remember the place per
//! hash; anything unexpected falls back to X4's own search. Turn on: native_gate_texture_find (on in every session;
//! this client's speed only). Limits: a changed site is counted (failures) and nothing stops; the stub pages stay
//! after the restore. The page, its stubs and the frozen switch of a site are a kept C part (c_kept.h).
//! History: docs/native/history/texture_find.md
mod c_api;
mod copies_filter;
mod lua_export;
mod session_arm;
mod sites_check;
mod state;
mod status_write;
mod types;
