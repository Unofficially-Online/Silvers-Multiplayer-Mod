//! Draw the sampled projectiles at the same display time as their ships.
//! The original view blocks stay intact and are put back after each frame.
mod banks_apply;
mod c_api;
mod control_arm;
mod endpoints_find;
mod frames_apply;
mod leads_compute;
mod pins_verify;
mod samples_read;
mod shots_find;
mod state;
mod status_write;
mod types;
mod x4_needs;
