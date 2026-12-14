//! X4's facts the rules read (a SequenceControlUnit, its state machine, a sequence's owner), our own sizes, and the
//! mirrors of C's animc_definition_t and animc_hold_row (types.h).
use core::ffi::c_int;
use core::sync::atomic::AtomicI64;

use x4::Cell;

/// A SequenceControlUnit's slot 6 (C: ANIMC_SEQ_SLOT6): only its samples are held.
pub const SEQ_SLOT6: u32 = 0x0116_9f40;
/// A SequenceControlUnit's waiting listeners: begin (C: ANIMC_UNIT_WAIT_BEGIN).
pub const UNIT_WAIT_BEGIN: usize = 0x40;
/// A SequenceControlUnit's waiting listeners: end (C: ANIMC_UNIT_WAIT_END).
pub const UNIT_WAIT_END: usize = 0x48;
/// The sequence's cached sample: its time (C: ANIMC_SEQ_CACHED_TIME).
pub const SEQ_CACHED_TIME: usize = 0x68;
/// A SequenceControlUnit's next state (C: ANIMC_UNIT_NEXT).
pub const UNIT_NEXT: usize = 0x30;
/// An animation state listener's state function in its vtable (C: ANIMC_LISTENER_STATE_SLOT).
pub const LISTENER_STATE_SLOT: usize = 0x11b0;
/// A SequenceControlUnit's state machine {begin, end} of state pointers (C: ANIMC_UNIT_DEFINITION).
pub const UNIT_DEFINITION: usize = 0x38;
/// A state's transitions {begin, end} (C: ANIMC_STATE_TRANSITIONS).
pub const STATE_TRANSITIONS: usize = 0x30;
/// One transition's size (C: ANIMC_TRANSITION).
pub const TRANSITION: usize = 0x90;
/// A transition's triggers {begin, end} (C: ANIMC_TRANSITION_TRIGGERS).
pub const TRANSITION_TRIGGERS: usize = 0x58;
/// The event type Attach registers for every transition with triggers (C: ANIMC_TRIGGER_EVENT).
pub const TRIGGER_EVENT: u32 = 0x1fc;
/// A transition's event types {begin, end}, four bytes each (C: ANIMC_TRANSITION_EVENTS).
pub const TRANSITION_EVENTS: usize = 0x70;
/// Definitions whose verdict is kept (C: ANIMC_DEFINITIONS).
pub const DEFINITIONS: usize = 4096;
/// Event types a definition's row keeps (C: ANIMC_DEF_TYPES).
pub const DEF_TYPES: usize = 8;
/// [sequence+0x58]: the owner's runtime ID (C: ANIMC_SEQ_OWNER).
pub const SEQ_OWNER: usize = 0x58;
/// The weapons' primary vtables (C: ANIMC_WEAPONS).
pub const WEAPONS: usize = 5;
/// U::DockingBay's primary vtable (C: ANIMC_DOCK_VT).
pub const DOCK_VT: u32 = 0x02ad_9ca0;
/// U::ProductionModule's primary vtable (C: ANIMC_PRODUCTION_VT).
pub const PRODUCTION_VT: u32 = 0x02b2_e9c0;
/// U::Weapon, U::Turret, U::MissileTurret, U::MissileLauncher, U::BombLauncher (C: animc_weapon_vt, types.h).
pub const WEAPON_VT: [u32; WEAPONS] = [0x02b6_8278, 0x02b6_e910, 0x02b0_0620, 0x02b0_2988, 0x02b5_fce8];
/// The image's end as a 9.00 RVA: a class is a vtable below it.
pub const IMAGE_END: usize = 0x06fa_9000;
/// Held samples' rows a session (C: ANIMC_HOLD_RING).
pub const HOLD_RING: usize = 4096;
/// States a definition may have, transitions a state may have.
pub const DEFINITION_MAX: usize = 4096;
/// Event types a transition may list, listeners rule 'next' reads.
pub const LIST_MAX: usize = 256;

/// One kept definition (C's animc_definition_t; holds and passed interlocked, the rest under the table's lock but
/// owner_vt, which the last asker writes).
#[repr(C)]
pub struct Definition {
    /// The definition's address (0: a free slot).
    pub definition: Cell<usize>,
    /// Its states' {begin, end} when read: another definition at a freed one's address has others.
    pub begin: Cell<usize>,
    /// See begin.
    pub end: Cell<usize>,
    /// The first state's key (the asset's).
    pub first_key: Cell<u64>,
    /// States read.
    pub states: Cell<u32>,
    /// Event types seen (may pass DEF_TYPES; only the first DEF_TYPES are kept).
    pub type_count: Cell<u32>,
    /// The first event types.
    pub types: Cell<[u32; DEF_TYPES]>,
    /// The last owner's primary vtable (a 9.00 RVA).
    pub owner_vt: Cell<u32>,
    /// 1: its state machine takes events.
    pub takes: Cell<c_int>,
    /// Samples held for it.
    pub holds: AtomicI64,
    /// Samples passed (an event-driven definition with an owner of another class).
    pub passed: AtomicI64,
}
x4::cell_struct!(Definition {
    definition,
    begin,
    end,
    first_key,
    states,
    type_count,
    types,
    owner_vt,
    takes,
    holds,
    passed
});

impl Definition {
    /// A free slot.
    pub const fn new() -> Self {
        Self {
            definition: Cell::new(0),
            begin: Cell::new(0),
            end: Cell::new(0),
            first_key: Cell::new(0),
            states: Cell::new(0),
            type_count: Cell::new(0),
            types: Cell::new([0; DEF_TYPES]),
            owner_vt: Cell::new(0),
            takes: Cell::new(0),
            holds: AtomicI64::new(0),
            passed: AtomicI64::new(0),
        }
    }
}

/// A definition as read (the plain values of a Definition; C's whole-struct copies).
#[derive(Clone, Copy, Default)]
pub struct Reading {
    /// The definition's address.
    pub definition: usize,
    /// Its states' begin.
    pub begin: usize,
    /// Its states' end.
    pub end: usize,
    /// The first state's key.
    pub first_key: u64,
    /// States read.
    pub states: u32,
    /// Event types seen.
    pub type_count: u32,
    /// The first event types.
    pub types: [u32; DEF_TYPES],
    /// The owner's class.
    pub owner_vt: u32,
    /// Its state machine takes events.
    pub takes: bool,
    /// Holds counted.
    pub holds: i64,
    /// Passes counted.
    pub passed: i64,
}

/// One held sample's row (C's animc_hold_row; the kept advance writes it, the rows read it).
#[repr(C)]
pub struct HoldRow {
    /// The gate's tick.
    pub tick: Cell<u64>,
    /// The owner's runtime ID.
    pub owner: Cell<u64>,
    /// The end of the finished stages (a double's bits).
    pub end_bits: Cell<u64>,
    /// 'a' ahead of the simulation, 'l' listeners wait, 'e' event-driven.
    pub kind: Cell<u32>,
    /// The client's context.
    pub context: Cell<u32>,
    /// Listeners waiting.
    pub count: Cell<u32>,
    /// The first four listeners' classes.
    pub classes: Cell<[u32; 4]>,
    /// X4's return addresses (9.00 RVAs).
    pub frames: Cell<[u32; 8]>,
}
x4::cell_struct!(HoldRow { tick, owner, end_bits, kind, context, count, classes, frames });
