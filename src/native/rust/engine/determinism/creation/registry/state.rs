//! What the registry keeps. The four hubs are statics under their C names: C code across the gate reads them in hot
//! hooks with no call; the rest is the module's state (C reads it through c_api.rs).
use x4::Component;
use x4::{AtomicI32, AtomicI64, Cell};

use super::types::{LeanMode, SLOTS};

x4::hub! {
    /// Each slot's bound X4 object (slot k at index k - 1); written by the bind (registry_fixture, gate.c), read by
    /// the per-ship hooks on any thread.
    pub static ACTOR_COMPONENTS: Cell<[Option<Component>; SLOTS]> = Cell::new([None; SLOTS]) => "actor_components";
}

x4::hub! {
    /// Each slot's runtime ID (slot k at index k - 1); written and read as `ACTOR_COMPONENTS`.
    pub static ACTOR_IDS: Cell<[u64; SLOTS]> = Cell::new([0; SLOTS]) => "actor_ids";
}

x4::hub! {
    /// 1 once the fixture reserved a ship: the hooks then report its updates; set by registry_reserve (C).
    pub static OBSERVING: AtomicI32 = AtomicI32::new(0) => "registry_observing";
}

x4::hub! {
    /// native_gate_path_lean; set by path_parallel's Lua method, read by the pathing threads.
    pub static LEAN_MODE: Cell<LeanMode> = Cell::new(LeanMode::OFF) => "lean_mode";
}

/// The module's state that is no hub.
#[repr(C, align(16))]
pub struct State {
    /// Differences counted in check mode (`LeanMode::CHECK`) by actor_all and path_parallel.
    pub lean_hint_bad: AtomicI64,
}

/// The one state.
pub static STATE: State = State { lean_hint_bad: AtomicI64::new(0) };
