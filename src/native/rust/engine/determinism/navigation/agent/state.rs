//! Everything the module keeps: one `State`, parts by concern, in C's types (C tests, core/gate.c, the
//! registry, the snapshot fixture and spline read and write them by their C names through c_api.rs).
//!
//! Owners: the boot thread installs and the stop restores the call; a fixture ship's sample is written by the
//! pathing thread that updates that ship and read by gate.agent on the UI thread; `calls` and `failures` are
//! counted on any pathing thread (atomic); the parameter part is the UI thread's (`enabled` set at boot). The
//! Agent update a thread is in (C's _Thread_local agent_current) is the C shell's: c_api.rs. Never a `&mut`
//! into it.
use x4::{AtomicU64, Cell, Flag};

use super::types::{ACTOR_SLOTS, Sample};

/// UpdateBatch's patched call (C's agent_install / agent_restore statics). Boot thread and the stop.
#[repr(C)]
pub struct Patch {
    /// The call's rel32 as X4 has it.
    pub original_rel: Cell<i32>,
    /// The rel32 to the thunk slot.
    pub patched_rel: Cell<i32>,
    /// Our rel32 is in X4's call.
    pub installed: Flag,
    /// The stop put X4's rel32 back.
    pub restored: Flag,
    /// Boot option 256: a fixture ship's update draws from its keyed stream.
    pub seeded: Flag,
    /// Boot option 512: never the cheap update.
    pub full: Flag,
}
x4::cell_struct!(Patch { original_rel, patched_rel, installed, restored, seeded, full });

/// A fixture's first flight-parameter refresh at a fixed point (C's params_* statics). UI thread.
#[repr(C)]
pub struct Params {
    /// native_gate_params_init (set by core/gate.c at boot).
    pub enabled: Flag,
    /// 1 once an actor's refresh ran (or a hot joiner kept its parameters).
    pub done: Cell<[u32; ACTOR_SLOTS]>,
    /// Refreshes run.
    pub calls: Cell<u32>,
    /// Hot joiners' actors marked done without a refresh.
    pub kept: Cell<u32>,
}
x4::cell_struct!(Params { enabled, done, calls, kept });

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// Each fixture ship's last update.
    pub samples: [Sample; ACTOR_SLOTS],
    /// The patched call.
    pub patch: Patch,
    /// Fixture updates run (Interlocked).
    pub calls: AtomicU64,
    /// Updates without the thread's random word, and updates left by an exception (Interlocked).
    pub failures: AtomicU64,
    /// The first parameter refresh.
    pub params: Params,
}

/// The one state.
pub static STATE: State = State {
    samples: [const { Sample::zero() }; ACTOR_SLOTS],
    patch: Patch {
        original_rel: Cell::new(0),
        patched_rel: Cell::new(0),
        installed: Flag::new(false),
        restored: Flag::new(false),
        seeded: Flag::new(false),
        full: Flag::new(false),
    },
    calls: AtomicU64::new(0),
    failures: AtomicU64::new(0),
    params: Params {
        enabled: Flag::new(false),
        done: Cell::new([0; ACTOR_SLOTS]),
        calls: Cell::new(0),
        kept: Cell::new(0),
    },
};
