//! Agent update: X4's whole pathing Agent update of a ship, keyed so it draws the same on every PC. X4 picks
//! a cheap or a full update before the steering runs, so the keying brackets the whole update: UpdateBatch's
//! call is aimed at thunk slot 256; a fixture ship draws from a stream keyed by tick, ship and call, the
//! thread's word put back after; other ships are keyed by actor_all. Also here: params_once, the first
//! parameter refresh at a fixed point. On in every session: native_gate_agent_rng, _agent_full, _params_init.
//! Stop 31: the install failed. Kept C: the thread's current Agent (a C _Thread_local path_transforms reads;
//! the shell defines it). History: docs/native/history/agent.md. C twin: determinism/navigation/agent.h.

mod c_api;

mod call_swap;
mod lua_export;
mod params_apply;
mod ship_identify;
mod state;
mod types;
mod update_key;
mod update_wrap;
