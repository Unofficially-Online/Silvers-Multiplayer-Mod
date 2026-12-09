//! Foot figure: a client neither draws its own player's stand-in figure nor points at it with its crosshair. The
//! figures are simulation objects every PC has; only this client's drawing (the own figure's body is not queued)
//! and picking (its four pick casts exclude the own figure) change. Presentation only, this client only.
//! Turn on: with native_gate_foot_avatars (on by default). History: docs/native/history/foot_figure.md
mod body_filter;
mod c_api;
mod figure_arm;
mod figure_find;
mod lua_export;
mod picks_install;
mod picks_restore;
mod pins_verify;
mod state;
mod status_write;
mod stub_write;
mod types;
