//! Gravidar players: every player's sector in every radar pass, as X4 does for player 1's. At the kick the MoveWorker
//! lists the other view points' sector indices; stubs in Gravidar::Run rerun X4's player-entry block for each (off by
//! default: +1.3 ms a step). Also the scanned marks for gravidar_wide's zone sort (native_gate_gravidar_scanned, on).
//! Kept C: sites.h (stubs, Run's two sites, arming, restore, ownership), c_shared.h (page, the sites' bytes).
//! History: docs/native/history/gravidar_players.md
pub mod c_api;
mod lua_export;
mod marks_write;
mod passes_set;
mod sectors_find;
mod state;
mod status_write;
mod types;

pub use state::STATE;
