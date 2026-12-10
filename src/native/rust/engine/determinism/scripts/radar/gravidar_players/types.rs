//! Gravidar players' limits and the pass list (C: determinism/scripts/radar/gravidar_players/types.h).
use x4::{AtomicU32, Cell};

/// Sectors listed for one pass at most.
pub const MAX: usize = 32;
/// View points at most (view_points.h's VIEW_MAX).
pub const VIEW_MAX: u32 = 8;
/// Bytes of one record of the worker's sector list (C's `/ 4u` of 8-byte words): its sector first.
pub const SECTOR_RECORD_BYTES: usize = 32;
/// FNV-1a's offset basis: the list hash of an empty pass.
pub const FNV_OFFSET: u64 = 0xcbf2_9ce4_8422_2325;
/// FNV-1a's prime.
pub const FNV_PRIME: u64 = 0x0000_0100_0000_01b3;

/// The pass's list (C's gplay_table; its layout is read by the stubs' machine code): written by the MoveWorker, read
/// by X4's radar thread.
#[repr(C)]
pub struct TableCells {
    /// Indices listed (published last).
    pub count: AtomicU32,
    /// The next index the stub takes.
    pub pos: AtomicU32,
    /// Player 1's entry (X4's own).
    pub own: Cell<u64>,
    /// The listed sector indices.
    pub index: Cell<[u64; MAX]>,
}

x4::cell_struct!(TableCells { count, pos, own, index });

const _: () = assert!(size_of::<TableCells>() == 272);
