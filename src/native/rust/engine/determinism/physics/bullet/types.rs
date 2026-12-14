//! The C registry, event rows and the cadence sample passed back to the neighbouring module.
use x4::Cell;
use x4::c::Opaque;

/// Number of open-addressed identity entries, a power of two.
pub const CAPACITY: usize = 16384;
/// Maximum rows between two clears.
pub const EVENTS: usize = 2048;

/// An identity belongs to one spawn even when X4 reuses the address.
#[repr(C)]
pub struct Identity {
    /// X4 address, null for an unused slot.
    pub object: Cell<Opaque>,
    /// Runtime ID checked on each Move.
    pub id: Cell<u64>,
    /// Spawn ordinal for this gun.
    pub spawn: Cell<u64>,
    /// Tick of the last Move.
    pub tick: Cell<u64>,
    /// Move ordinal in that tick.
    pub calls: Cell<u64>,
    /// Fixture actor.
    pub actor: Cell<u32>,
    /// Upgrade slot on that actor.
    pub slot: Cell<u32>,
}
x4::cell_struct!(Identity { object, id, spawn, tick, calls, actor, slot });

/// A creation or Move row written on the frame thread.
#[repr(C)]
pub struct Event {
    /// Tick when the event was appended.
    pub tick: Cell<u64>,
    /// Lifetime spawn ordinal of the parent gun.
    pub spawn: Cell<u64>,
    /// Move ordinal, zero for a creation.
    pub call: Cell<u64>,
    /// Word presented to X4.
    pub before: Cell<u64>,
    /// Word after the original Move.
    pub after: Cell<u64>,
    /// Last test time bits before Move.
    pub check_before: Cell<u64>,
    /// Last test time bits after Move.
    pub check_after: Cell<u64>,
    /// Fixture actor.
    pub actor: Cell<u32>,
    /// Upgrade slot.
    pub slot: Cell<u32>,
    /// Creation marker as passed by the caller.
    pub created: Cell<u32>,
    /// Hit count before Move.
    pub hits_before: Cell<i32>,
    /// Hit count after Move.
    pub hits_after: Cell<i32>,
}
x4::cell_struct!(Event {
    tick,
    spawn,
    call,
    before,
    after,
    check_before,
    check_after,
    actor,
    slot,
    created,
    hits_before,
    hits_after
});

/// Stack sample owned by the cadence module during a Move.
#[repr(C)]
#[derive(Default)]
pub struct Cadence {
    /// Current time.
    pub now: f64,
    /// Next time.
    pub next: f64,
    /// Time of the last test.
    pub last: f64,
    /// Cadence read succeeded.
    pub valid: u32,
}
