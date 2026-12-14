//! Event RNG's constants, modes and row record (C: determinism/random/event_rng/types.h).
use x4::{AtomicI64, Cell};

/// The seed domain of a delivery's word ("X4LEVNTR").
pub const DOMAIN: u64 = 0x5834_4c45_564e_5452;
/// The gate stop this module asks for (150 is the gravidar wide module's).
pub const STOP_REASON: u32 = 151;
/// Generator steps counted before a scope's draws are called unknown.
pub const STEP_CAP: u32 = 4096;
/// Rows kept in the ring.
pub const RING: usize = 16384;
/// Our "no RVA" mark for a vtable outside the image (C's 0xffffffffu).
pub const NO_RVA: u32 = u32::MAX;
/// A delivery's draws above the cap (C's UINT32_MAX).
pub const UNKNOWN_DRAWS: u32 = u32::MAX;

x4::c_enum! {
    /// What the module does with a delivery's word.
    pub Mode: i32 {
        /// Not armed.
        OFF = 0,
        /// The word stays native; the draws are only counted.
        OBSERVE = 1,
        /// The word is keyed for the delivery and put back after.
        KEY = 2,
    }
}

/// One delivery's row (C's event_rng_row_t), written field by field; `ready` is -1 while it is written and the
/// row's index once it is (published with an interlocked exchange).
#[repr(C)]
pub struct RowCells {
    /// The row's index when complete, -1 while being written.
    pub ready: AtomicI64,
    /// The tick it was delivered in.
    pub tick: Cell<u64>,
    /// The source's portable key (or its vtable RVA).
    pub key: Cell<u64>,
    /// The due time's bits.
    pub due: Cell<u64>,
    /// The word on entry.
    pub entry: Cell<u64>,
    /// The source's vtable RVA.
    pub source_type: Cell<u32>,
    /// The event's vtable RVA.
    pub event_type: Cell<u32>,
    /// Generator steps inside the delivery (UNKNOWN_DRAWS above the cap).
    pub draws: Cell<u32>,
    /// The key's class (saved, created, none).
    pub key_class: Cell<u8>,
    /// 1 when the word was keyed.
    pub keyed: Cell<u8>,
    /// C's tail padding (the struct is 8-aligned).
    pub pad: Cell<[u8; 2]>,
}
x4::cell_struct!(RowCells {
    ready,
    tick,
    key,
    due,
    entry,
    source_type,
    event_type,
    draws,
    key_class,
    keyed,
    pad
});

const _: () = assert!(size_of::<RowCells>() == 56);
