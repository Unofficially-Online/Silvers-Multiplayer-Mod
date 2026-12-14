//! The module's numbers, X4's shot function type and its records (C's weapon_fire/types.h).
use x4::Cell;
use x4::c::Opaque;

/// The seed domain of a shot: the ASCII text "WFIRESHT" (C's WFIRE_DOMAIN).
pub const DOMAIN: u64 = 0x5746_4952_4553_4854;
/// The slot-998 entries taken: U::Weapon's and U::Turret's (C's WFIRE_ENTRIES).
pub const ENTRIES: usize = 2;
/// Entries of the ordinal table; a power of two (C's WFIRE_ORDINALS).
pub const ORDINALS: usize = 4096;
/// Slots an ordinal lookup tries before the table counts as full (C's `n < 64`).
pub const PROBES: u32 = 64;
/// The frame's first keyed shots kept for the status (C's WFIRE_FRAME_SHOTS).
pub const FRAME_SHOTS: usize = 16;
/// X4's own answer for a shot not made (C's WFIRE_NO_SHOT).
pub const NO_SHOT: f64 = -1.0;
/// The stop reason of a failed check (C's WFIRE_STOP_REASON; gate.c stops with it).
pub const STOP_REASON: u32 = 132;

/// X4's per-shot function (C's wfire_fn): the weapon, two pointers, the shot index, then eight words (the fifth
/// argument is the shot's time); the shot's result.
pub type ShotFn = extern "C" fn(Opaque, Opaque, Opaque, u64, u64, u64, u64, u64, u64, u64, u64, u64) -> f64;

/// The eight words after the shot index, forwarded to X4 as they came (C's a5..a12).
#[derive(Clone, Copy)]
pub struct ShotWords(pub [u64; 8]);

/// One weapon's call ordinal in a tick (C's wfire_ordinal_t): written by the simulation thread.
#[repr(C)]
pub struct Ordinal {
    /// The weapon's portable key; 0 free.
    pub key: Cell<u64>,
    /// The tick the count belongs to.
    pub tick: Cell<u64>,
    /// Shots of the weapon in that tick.
    pub count: Cell<u64>,
}
x4::cell_struct!(Ordinal { key, tick, count });

impl Ordinal {
    /// A free entry (C's zero-initialised element).
    pub const fn zero() -> Self {
        Self { key: Cell::new(0), tick: Cell::new(0), count: Cell::new(0) }
    }
}

/// One keyed shot of the frame, for the status (C's wfire_shot_t).
#[repr(C)]
pub struct FrameShot {
    /// The weapon's portable key.
    pub key: Cell<u64>,
    /// The shot index.
    pub shot: Cell<u64>,
}
x4::cell_struct!(FrameShot { key, shot });

impl FrameShot {
    /// An empty entry (C's zero-initialised element).
    pub const fn zero() -> Self {
        Self { key: Cell::new(0), shot: Cell::new(0) }
    }
}
