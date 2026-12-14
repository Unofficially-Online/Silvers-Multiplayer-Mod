//! The arena's layout, the slot table's entries, the rows and the audit walk's entries.
use x4::{AtomicI64, Cell};

/// Bytes of one macro's slot (C's MA_SLOT).
pub const SLOT_BYTES: u32 = 0x200;
/// Bytes of the arena: one slot per value of the hash's low 32 bits (C's MA_REGION).
pub const REGION_BYTES: u64 = (1u64 << 32) * SLOT_BYTES as u64;
/// Bits of the slot table's index (C's MA_TABLE_BITS).
pub const TABLE_BITS: u32 = 18;
/// Entries of the slot table (C's MA_TABLE).
pub const TABLE: usize = 1 << TABLE_BITS;
/// Slots tried for one macro before it falls back to X4's heap (C's MA_PROBES).
pub const PROBES: u32 = 65536;
/// Rows kept in the ring (C's MA_RING).
pub const RING: usize = 1024;
/// Ticks between two audits (C's MA_AUDIT_EVERY).
pub const AUDIT_EVERY: u64 = 600;
/// The slot table's Fibonacci multiplier (2^32 over the golden ratio).
pub const FIBONACCI: u32 = 2_654_435_761;
/// The longest id text that is hashed; a longer or empty one hashes as "".
pub const ID_LENGTH_LIMIT: u64 = 4096;
/// An MSVC std::string keeps its text inline below this capacity.
pub const INLINE_CAPACITY: u64 = 16;
/// Entries one audit walk takes at most (order_canon's AO_MAX).
pub const AUDIT_ENTRIES: usize = 200_000;
/// The boot phase whose frames are admitted (C's `boot_phase != 3`).
pub const PHASE_ADMITTED: i32 = 3;

/// What a row reports (C's MA_ROW_*).
#[derive(Clone, Copy)]
#[repr(u8)]
pub enum RowKind {
    /// A macro took another slot: its own held another id.
    Collision = 0,
    /// A macro took another slot: a live macro had its id.
    Duplicate = 1,
    /// The UI's temporary macro went to the heap.
    Ui = 2,
    /// A database macro went to the heap (no slot, or a size other than a slot's).
    Fallback = 3,
    /// The audit found a macro outside the arena.
    Outside = 4,
    /// The audit found a macro at a slot its id does not lead to.
    Misplaced = 5,
}

/// The rows' kind names, by kind number (an unknown kind prints as the first).
pub const KIND_NAMES: [&str; 6] = ["collision", "duplicate", "ui", "fallback", "outside", "misplaced"];

/// One entry of the slot table (C's ma_entry_t): a slot in use, its id, whether a macro lives there.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Entry {
    /// The id whose hash led here (or probed from it).
    pub id: u64,
    /// The slot's number (the id hash's low 32 bits, or one probed after it).
    pub slot: u32,
    /// 1 once the slot was given out.
    pub used: u8,
    /// 1 while a macro lives in the slot.
    pub live: u8,
    /// C's tail padding (zero in VirtualAlloc'd memory).
    pub pad: [u8; 2],
}
x4::plain_struct!(Entry { id, slot, used, live, pad });

/// One row of the ring (C's ma_row_t), written field by field; `ready` is -1 while it is written and the row's
/// index once it is (published with an interlocked exchange).
#[repr(C)]
pub struct RowCells {
    /// The row's index when complete, -1 while being written.
    pub ready: AtomicI64,
    /// The tick it was written in.
    pub tick: Cell<u64>,
    /// The macro's id (or the audited entry's 32-bit id).
    pub id: Cell<u64>,
    /// The id that held the slot, or the audited macro's address.
    pub other: Cell<u64>,
    /// The slot taken or found.
    pub slot: Cell<u32>,
    /// A RowKind.
    pub kind: Cell<u8>,
    /// C's tail padding (the struct is 8-aligned).
    pub pad: Cell<[u8; 3]>,
}
x4::cell_struct!(RowCells { ready, tick, id, other, slot, kind, pad });

const _: () = assert!(size_of::<RowCells>() == 40);

/// One macro of the audit walk (order_canon's ao_entry_t): its address and its 32-bit id.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct AuditEntry {
    /// The macro's address.
    pub address: u64,
    /// The id the database keys it by.
    pub id: u32,
    /// C's tail padding.
    pub pad: [u8; 4],
}
x4::plain_struct!(AuditEntry { address, id, pad });
