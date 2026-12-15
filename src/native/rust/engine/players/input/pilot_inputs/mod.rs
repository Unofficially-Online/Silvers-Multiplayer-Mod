//! Pilot input windows, record exchange, controller ownership, request replay and diagnostics.
//! The gate owns shared state. The launcher still reads its early-start file through C.
mod c_api;
mod controls_apply;
mod entry_install;
mod entry_restore;
mod handover_apply;
mod lua_export;
mod magnet_apply;
mod presence_resolve;
mod presence_write;
mod proposal_read;
mod record_decode;
mod record_encode;
mod records_apply;
mod records_latch;
mod release_apply;
mod request_apply;
mod script_compute;
mod slot_resolve;
mod state;
mod status_write;
mod targets_compute;
mod types;
mod why_write;
mod window_arm;
mod x4_needs;
