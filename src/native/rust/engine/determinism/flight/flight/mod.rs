//! Flight: X4's Steering flight update of a ship, keyed, and every new Steering model's wander angles. A
//! fixture ship's update draws from a word keyed by tick, ship and call, with fresh obstacle geometry and
//! always the full update; other ships are keyed by actor_all. Every new Steering model starts its wander
//! straight ahead, so a loaded save's mines and fleeing ships wander alike on every PC. The vtable entry
//! leads to our update, the constructor's head to thunk slot 640. On in every session:
//! native_gate_flight_rng, _flight_full, _avoidance_refresh, _steering_init. Stop 28: the install failed; 55:
//! a fatal fault (the fault rows name it). Kept C: flight_step_observer (c_shared.h). History:
//! docs/native/history/flight.md
mod avoidance_read;
mod c_api;
mod entry_patch;
mod faults_log;
mod identity_check;
mod lua_export;
mod model_init;
mod register;
mod state;
mod types;
mod update_key;
