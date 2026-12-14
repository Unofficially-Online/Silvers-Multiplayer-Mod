//! Everything shape keeps, in C's statics' types (gate.c, the join's shape hold and the tests read them by
//! their C names through c_api.rs). The UI thread writes all of it: at boot (install), in the frame (the
//! update, the docks' binding, the Lua rows) and at the stop; failures also from an unwound update
//! (interlocked).
use x4::{Address, AtomicU64, Cell};

use super::types::*;

/// The module's state (C's shape_* statics).
#[repr(C, align(16))]
pub struct State {
    /// Each keyed record's last update, by actor - 1 and record.
    pub samples: Cell<[[Sample; RECORDS]; ACTOR_CAPACITY]>,
    /// Each record's holder made due (the join's shape hold clears it).
    pub initialized: Cell<[[HolderKey; RECORDS]; ACTOR_CAPACITY]>,
    /// Each dock's extra records by role.
    pub extra: Cell<[[ExtraIdentity; EXTRA_ROLES]; DOCKS]>,
    /// Extra roles registered.
    pub extra_registered: Cell<u32>,
    /// Extra roles given a new body.
    pub extra_replaced: Cell<u32>,
    /// The docking fixture's two docks.
    pub dock_objects: Cell<[Address; DOCKS]>,
    /// Their anchors.
    pub dock_anchors: Cell<[Address; DOCKS]>,
    /// The docks' runtime IDs.
    pub dock_ids: Cell<[u64; DOCKS]>,
    /// The anchors' runtime IDs.
    pub dock_anchor_ids: Cell<[u64; DOCKS]>,
    /// 1: the docks' records are keyed too (native_gate_docking_shape_rng).
    pub docking: Cell<i32>,
    /// 1: every dock refresh is due at once (native_gate_docking_shape_refresh).
    pub dock_full: Cell<i32>,
    /// Docks bound.
    pub dock_registered: Cell<u32>,
    /// 1 while the entry jumps to our hook.
    pub installed: Cell<i32>,
    /// 1 when the restore put X4's word back.
    pub restored: Cell<i32>,
    /// 1: keyed records draw from their own word (native_gate_shape_rng).
    pub seeded: Cell<i32>,
    /// 1: a new holder is due at once (native_gate_shape_initial_refresh).
    pub initial: Cell<i32>,
    /// First refreshes made due.
    pub inits: Cell<u32>,
    /// The entry's first eight bytes as X4 has them.
    pub original_word: Cell<u64>,
    /// The same with our jump.
    pub patched_word: Cell<u64>,
    /// Keyed updates.
    pub calls: Cell<u64>,
    /// Failures: an unreadable record, holder or thread word (plain), an unwound update (interlocked); one
    /// stops the gate (stop 46).
    pub failures: AtomicU64,
    /// Dock refreshes the full cadence forced.
    pub forced_refreshes: Cell<u64>,
    /// What each record held when last seen.
    pub identities: Cell<[[Identity; RECORDS]; ACTOR_CAPACITY]>,
    /// The SHAPE_LIFETIME rows.
    pub lifetimes: Cell<[Lifetime; LIFETIMES]>,
    /// Rows in the ring.
    pub lifetime_count: Cell<u32>,
    /// Rows lost to a full ring.
    pub lifetime_dropped: Cell<u64>,
    /// Rows made since the start (each row's ordinal).
    pub lifetime_calls: Cell<u64>,
}

/// The one instance.
pub static STATE: State = State {
    samples: Cell::new([[Sample::ZERO; RECORDS]; ACTOR_CAPACITY]),
    initialized: Cell::new([[HolderKey::ZERO; RECORDS]; ACTOR_CAPACITY]),
    extra: Cell::new([[ExtraIdentity::ZERO; EXTRA_ROLES]; DOCKS]),
    extra_registered: Cell::new(0),
    extra_replaced: Cell::new(0),
    dock_objects: Cell::new([Address::NULL; DOCKS]),
    dock_anchors: Cell::new([Address::NULL; DOCKS]),
    dock_ids: Cell::new([0; DOCKS]),
    dock_anchor_ids: Cell::new([0; DOCKS]),
    docking: Cell::new(0),
    dock_full: Cell::new(0),
    dock_registered: Cell::new(0),
    installed: Cell::new(0),
    restored: Cell::new(0),
    seeded: Cell::new(0),
    initial: Cell::new(0),
    inits: Cell::new(0),
    original_word: Cell::new(0),
    patched_word: Cell::new(0),
    calls: Cell::new(0),
    failures: AtomicU64::new(0),
    forced_refreshes: Cell::new(0),
    identities: Cell::new([[Identity::ZERO; RECORDS]; ACTOR_CAPACITY]),
    lifetimes: Cell::new([Lifetime::ZERO; LIFETIMES]),
    lifetime_count: Cell::new(0),
    lifetime_dropped: Cell::new(0),
    lifetime_calls: Cell::new(0),
};

/// One more failure counted by the UI thread (C's plain `++shape_failures`).
pub fn failure_count() {
    STATE.failures.store(STATE.failures.load(x4::Ordering::Relaxed).wrapping_add(1), x4::Ordering::Relaxed);
}

/// The sample of `actor` (1-based) and record `which`, field by field.
pub fn sample(actor: u32, which: u32) -> &'static SampleCells {
    let table = STATE.samples.as_ptr().cast::<[[SampleCells; RECORDS]; ACTOR_CAPACITY]>();
    &x4::c::refer(table.cast_const()).expect("shape samples")[actor as usize - 1][which as usize]
}
