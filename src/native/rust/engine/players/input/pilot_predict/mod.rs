//! Pilot predict: shows a piloted ship a few steps ahead of the simulation, on the predicting PC only. Fits a
//! per-axis response model to the ship's own driven steps and runs it over the records already on the wire, so the
//! display can lead the input delay; also the shared pose math (own_predict, the render and solver modules and
//! foot_predict call it). Kept C (players/input/pilot_predict_kept.h): the present mode's pins and slot 10's
//! display hand-over, whose write to X4's memory the core does not offer.
//! Turn on: native_gate_pilot_predict = 'observe' or 'present' (excluded from sessions; own_predict replaced it).
//! History: docs/native/history/pilot_predict.md
mod c_api;
mod camera_count;
mod display_smooth;
mod limits_set;
mod lua_export;
mod model_fit;
mod model_run;
mod pending_parse;
mod pose_measure;
mod pose_read;
mod prediction_arm;
mod prediction_verify;
mod rotation_compose;
mod slot_compute;
mod state;
mod status_write;
mod targets_future;
mod types;
mod view_read;
mod view_verify;
