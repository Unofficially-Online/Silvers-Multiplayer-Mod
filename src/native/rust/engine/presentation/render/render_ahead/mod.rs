//! Draw nearby ships with the player's prediction horizon, smoothing the change from the previous guess.
//! The same table supplies the frame, the HUD, shot endpoints and the manual aim correction.
mod arc_compute;
mod c_api;
mod graves_count;
mod hud_apply;
mod motion_compute;
pub(crate) mod picture_read;
mod poses_compute;
mod session_arm;
mod ships_filter;
mod state;
mod status_write;
mod steps_apply;
pub(super) mod types;
mod x4_needs;
