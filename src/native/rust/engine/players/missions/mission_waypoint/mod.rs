//! Mission waypoint: in a script frame, player.activemissionwaypoint is that player's simulation waypoint.
//! X4 keeps the waypoint of the mission a client shows, so a script comparing with it ran on one PC only.
//! Inside a simulation script frame the property answers from a record the gate computes with X4's own steps.
//! Turn on: native_gate_mission_waypoint (on by default; needs native_gate_missions_per_player). Limits: off
//! in mixed Windows/Linux games (no Linux twin). Refreshed every 30 ticks or at a mission change.
//! History: docs/native/history/mission_waypoint.md
mod c_api;
mod frame_rule;
mod lua_export;
mod patch_install;
mod slot_pass;
mod state;
mod status_write;
mod types;
