//! Own predict: the own ship is drawn where the simulation will have it, so it answers the controls at once.
//! Each step it predicts the slot ships from the newest simulated pose and the pending records, with models of X4's
//! controls and flight fitted as it goes; in each draw a slot ship's pose block holds the prediction. Display only.
//! Written in parts: the models (least squares, the command model, the axes' and rates' models, the feel rules)
//! are Rust; the records, the rate paths, smoothing, steps, presenting, control and rows are kept C (c_kept.h)
//! until their parts follow.
//! History: docs/native/history/own_predict.md
mod axes_compute;
mod c_api;
mod channels_find;
mod command_compute;
mod lua_export;
mod rates_compute;
mod rules_set;
mod squares_compute;
mod state;
mod types;
