//! Render midstep: one more picture drawn in the middle of each step, so a busy scene still shows two a step. The
//! MoveWorker builds it right after the step's pathing join, when nothing else runs; the main thread, parked in
//! X4's frame wait, flips the lists and draws and presents it at its due time (C: presentation/render/
//! render_midstep.h; history docs/native/history/render_midstep.md).
//! Part 1 in Rust, written in readable form, not yet proven (off by default: modules.txt `c`): the state, the
//! presents and the adaptive rule, the two rows, the configuration and the Lua methods. Kept C (c_kept_*.h): the
//! wait site, X4's conditions, the MoveWorker side, the main thread side and the pins.
mod c_api;
mod fits_check;
mod lua_export;
mod presents_note;
mod state;
mod status_write;
mod types;
