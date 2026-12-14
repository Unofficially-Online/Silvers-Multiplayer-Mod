//! Gravidar deadlines: a sector's radar factor pass and its radar units' scan times the same on every PC.
//! A field sector's first pass runs in its first gated frame, a low-attention pass draws from a word keyed by tick
//! and sector, and at the first step active units' scan times reset. The Move hook, its pins and the slot check
//! stay C (c_kept.h); the Linux gate keeps its own C variant. Needs gravidar_time_sync and world identities.
//! History: docs/native/history/gravidar_deadlines.md
mod c_api;
mod deadlines_arm;
mod deadlines_restore;
mod lua_export;
mod move_apply;
mod scan_times_set;
mod sectors_find;
mod state;
mod status_write;
mod types;

pub use state::STATE;
