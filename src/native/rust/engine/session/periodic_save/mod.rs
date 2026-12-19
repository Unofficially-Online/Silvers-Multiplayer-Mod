//! Periodic save: every client saves the world at the same tick while the session plays on, so a split that
//! shows after an hour can be replayed from a save minutes before it. X4's own save runs at the boundary after
//! the step; its hash and the older save's removal run on a job's thread.
//! Turn on: native_gate_save_every (ticks), set by tools/build_play_overlay.py.
//! The Windows file work (mpsave folder, a job's hash and delete) and X4's checks and save stay C
//! (periodic_save/c_kept.h). History: docs/native/history/periodic_save.md
mod c_api;
mod engine_check;
mod flag_read;
mod jobs_apply;
mod jobs_find;
mod lua_export;
mod quit_save;
mod result_write;
mod save_apply;
mod save_arm;
mod state;
mod types;
mod volume_read;
