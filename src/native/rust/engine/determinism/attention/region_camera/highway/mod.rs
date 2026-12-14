//! Region camera's highway part (C's region_camera/highway.h): highway_rows (the spline parameter's inputs and
//! settings, passed to X4 and noted in a diagnostic ring), every player's highway frame (X4's UniverseFrameUpdate
//! highway block run for each further stand-in's controllable), and the status rows and arms of the highway rows
//! and the policy pick rows.
pub mod highway_frames_apply;
pub mod highway_rows_log;
pub mod pick_rows_show;
