//! Own predict: the own ship is drawn where the simulation will have it, so it answers the controls at once.
//! Each step it predicts the slot ships from the newest simulated pose and the pending records, with models of X4's
//! controls and flight fitted as it goes; in each draw a slot ship's pose block holds the prediction. Display only.
//! Written in parts: the models (least squares, the command model, the axes' and rates' models, the feel rules)
//! are Rust; the records, the rate paths, smoothing, steps, presenting, control and rows are kept C (c_kept.h)
//! until their parts follow.
//! History: docs/native/history/own_predict.md
// The parts index as the C does (C's indices, C's order of operations).
#![allow(clippy::needless_range_loop)]
mod axes_compute;
mod c_api;
mod channels_find;
mod command_compute;
mod corrections_compute;
mod frames_compute;
mod held_compute;
mod horizons_set;
mod lua_export;
mod paths_compute;
mod poses_compute;
mod predictions_arm;
mod predictions_verify;
mod rates_compute;
mod record;
mod records_find;
mod rules_set;
mod slot;
mod slots_compute;
mod squares_compute;
mod state;
mod steps_compute;
mod sums_compute;
mod types;
