//! Render midstep: one more picture drawn in the middle of each step, so a busy scene still shows two a step. The
//! MoveWorker builds it right after the step's pathing join, when nothing else runs; the main thread, parked in
//! X4's frame wait, flips the lists and draws and presents it at its due time (C: presentation/render/
//! render_midstep.h; history docs/native/history/render_midstep.md).
//! Parts 1 to 5 in Rust, written in readable form (off by default: modules.txt `c`): the state, the presents and
//! the adaptive rule, the two rows, the configuration, the Lua methods (part 1), the wait site's install, check and
//! restore (part 2), the conditions X4 draws under (part 3), the MoveWorker's due time (part 4), the MoveWorker
//! side: slot 10's replay and the handshake after the pathing join (part 5). Kept C (c_kept_*.h): the main thread
//! side (rmid_wait) and the pins.
mod c_api;
mod conditions_read;
mod due_plan;
mod fits_check;
mod lua_export;
mod presents_note;
mod site_install;
mod state;
mod status_write;
mod types;
mod worker_join;
