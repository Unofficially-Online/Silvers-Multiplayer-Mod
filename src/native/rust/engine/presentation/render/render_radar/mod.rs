//! Turn the HUD radar with the drawn ship while the engine is drawing, then restore its original view.
//! Matching the camera's rotation model is required even when the pilot's prediction is active.
mod banks_apply;
mod bars;
mod c_api;
mod cameras_read;
mod changes_compute;
mod control_arm;
mod draws_apply;
mod frames_compute;
mod models_resolve;
mod pins_verify;
mod ships_find;
mod status_write;
mod types;
mod x4_needs;
