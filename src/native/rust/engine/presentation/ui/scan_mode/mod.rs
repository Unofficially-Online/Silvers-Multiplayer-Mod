//! Scan mode: X4's scan mode and a ship's deep scan work for every player, the same on every client. X4's mode is
//! the player's activity and its scripts hear player 1 only; the deep scan's progress runs in a per-frame update
//! players 2..N do not have. The mode's key rides the stock record into X4's handler; each slot's replay steps the
//! deep scan, and X4's own per-frame progress is jumped over (two sites). History: docs/native/history/scan_mode.md.
mod c_api;
mod diagnosis_write;
mod hook_install;
mod hook_restore;
mod hud_apply;
mod lua_export;
mod mode_apply;
mod mode_read;
mod pins_verify;
mod scan_apply;
mod state;
mod status_write;
mod types;
