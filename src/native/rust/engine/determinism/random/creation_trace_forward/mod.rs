//! Creation trace forwarders: the functions X4 calls instead of its nine hooked creation calls (Generate,
//! InitializeShip, pilot, NavigationController, Agent, movement setter, Random::FloatState, the controller
//! create's SendEventImmediate query and PostEvent). Each opens a trace record, calls X4's original exactly
//! once with the same arguments and closes it; a fault in the original aborts the record and goes on
//! unwinding, and the thread's last error is kept. Generate's forwarder is also the ship-loadout key's hook:
//! it brackets the call with the spawn RNG scope. On: Generate's in every session (native_gate_spawn_rng =
//! 'key', thunk slot 3072); the other eight while the creation trace is installed
//! (native_gate_creation_trace_schema = 2, off). C: determinism/random/creation_trace_forward.h; card:
//! RESHAPE/inventory/port/cards/determinism-random-creation_trace_forward.md.
pub mod c_api;
mod calls_record;
mod forward_run;
mod scoped_run;
mod types;
