//! The C record shapes are checked at the bridge. The wire format never copies their padding.
/// Number of ships in one complete fixture.
pub const ACTORS: usize = 12;
/// Maximum encoded frame size in bytes.
pub const CAPACITY: usize = 4096;
/// Required set of canonical actor fields.
pub const COVERAGE: u32 = 31;
/// Capacity for one terminated identifier.
pub const NAME_SIZE: usize = 64;
/// Capacity of the temporary encoded actor.
pub const ROW_SIZE: usize = 320;

/// A transform and references from one simulation bank.
#[repr(C)]
pub struct Bank {
    /// Position followed by three basis vectors as raw float bits.
    pub transform: [u32; 12],
    /// Saved component IDs of the two references.
    pub refs: [u64; 2],
}

/// A ship selected by the portable contract.
#[repr(C)]
pub struct Actor {
    /// Saved identity of the ship.
    pub saved: u64,
    /// Saved identity of the parent.
    pub parent: u64,
    /// Raw double bits of the hull value.
    pub hull: u64,
    /// One-based position in the fixture manifest.
    pub fixture_slot: u16,
    /// Must identify a present actor.
    pub present: u8,
    /// Must identify a ship.
    pub kind: u8,
    /// Must identify the agreed controller type.
    pub controller: u8,
    /// Bit set of fields the exporter supplied.
    pub coverage: u32,
    /// Terminated macro identifier.
    pub macro_name: [u8; NAME_SIZE],
    /// Terminated owner identifier.
    pub owner: [u8; NAME_SIZE],
    /// Transform from the current bank.
    pub active: Bank,
    /// Transform from the other bank.
    pub other: Bank,
}

/// All canonical records at the barrier.
#[repr(C)]
pub struct Frame {
    /// Hash of the portable fixture contract.
    pub contract: [u8; 32],
    /// Completed fixture tick.
    pub tick: u64,
    /// Raw double bits of the game clock.
    pub game: u64,
    /// Number of calls into the frame tick.
    pub calls: u64,
    /// Number of returns from the frame tick.
    pub returns: u64,
    /// Tick named by the last receipt.
    pub receipt_tick: u64,
    /// The fixture admits no commands from either slot.
    pub commands: [u32; 2],
    /// Rows ordered by saved identity.
    pub actors: [Actor; ACTORS],
}
