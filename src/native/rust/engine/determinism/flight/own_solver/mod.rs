//! Own solver (measurement and display, off by default): this client's own ship flown ahead by X4's own motion
//! solver on a copy of its block. The solver call goes through a stub; for the own ship the words X4 put in and
//! the block after each call are latched, step slot 6 replays them against X4's pose ('observe') and flies the
//! path the own-ship prediction draws ('present'). It writes nothing of the simulation.
//! C twin: determinism/flight/own_solver.h; kept C part: own_solver/c_kept.h (own_predict's command model).

pub mod c_api;

mod block_read;
mod call_latch;
mod clock_compute;
mod deltas_compute;
mod drive_read;
mod hook_arm;
mod hook_restore;
mod lua_export;
mod path_compute;
mod replay_compute;
mod site_verify;
mod state;
mod status_write;
mod step_compute;
mod types;

// What near_solver, its family, uses: the state, the block copy, the clock, the controller, the page and the site.
pub use block_read::copy_moved;
pub use call_latch::controller;
pub use clock_compute::{DONE_WORD, STEP_WORD, TIME_WORD, clock, now_us};
pub use hook_arm::page_fits;
pub use site_verify::target_address;
pub use types::{NO_POSE, Pose, SolverState, WORDS};
