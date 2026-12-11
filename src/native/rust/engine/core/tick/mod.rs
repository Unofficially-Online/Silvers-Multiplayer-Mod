//! Tick: the simulation step rate and the pacing of steps to real time, shared by every module. Every
//! admitted step advances game and real time by exactly dt = 1/hz, the same bits on every client; pacing
//! holds a step that came early, so the world runs at real time (it changes no simulated value). Turn on:
//! native_gate_tick_hz = 30 (session default, any whole rate 20..60); native_gate_tick_pace (on). Limits: the
//! relay must run the same rate (--tick-hz). History: docs/native/history/tick.md
mod c_api;
mod deadlines_compute;
mod dt_compute;
mod frames_count;
mod pace_apply;
mod pauses_apply;
mod rate_set;
mod state;
mod types;
