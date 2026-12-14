//! Fixed capacities and the two descriptors shared with C.
use x4::data::{gravidar, gravidar_scan_entry, gravidar_zone_group};

/// The call site is untouched.
pub const OFF: i32 = 0;
/// Delay nonempty wide lists until the last occupied group.
pub const WIDE: i32 = 1;
/// Sort the groups of each sector before a gated pass.
pub const SORT: i32 = 2;
/// Sector list stride.
pub const RECORD: usize = gravidar::SECTOR_ENTRY_SIZE as usize;
/// A complete group, including the neighbour vector.
pub const GROUP: usize = gravidar_zone_group::proposed::SIZE as usize;
/// Scan entry stride.
pub const ENTRY: usize = gravidar_scan_entry::STRIDE as usize;
/// Limit on the worker's sector vector.
pub const RECORDS_MAX: usize = 65536;
/// Limit on the sector's group vector.
pub const GROUPS_MAX: usize = 65536;
/// Maximum number of lists saved for one scan.
pub const PENDING: usize = 1024;
/// Maximum number of permutations to undo.
pub const SECTORS: usize = 4096;
/// Number of indices available to all sectors together.
pub const GROUPS: usize = 65536;
/// Groups or neighbour indices that fit in one scratch area.
pub const SCRATCH: usize = 4096;
/// One plan per record in this prefix of the sector list.
pub const PLANS: usize = 8192;
/// Index capacity across all cached plans.
pub const POOL: usize = 131072;
/// A saved identity is stable across generations.
pub const SAVED: u32 = 0;
/// A runtime-only identity does not contribute to the order digest.
pub const NONE: u32 = 2;
/// One multiplication per pointer or key.
pub const PRIME: u64 = 0x100_0000_01b3;

/// A sector whose groups must be restored at settle.
#[derive(Clone, Copy)]
#[repr(C)]
pub struct Sorted {
    /// Address of the sector record when the sort began.
    pub record: usize,
    /// Original beginning of the group vector.
    pub begin: usize,
    /// Original exclusive end, checked again before undo.
    pub end: usize,
    /// Digest of the original zone order used to check restoration.
    pub zones: u64,
    /// Starting index in the saved permutation tables.
    pub first: u32,
    /// Number of groups in the saved range.
    pub count: u32,
}

/// A cached permutation. A zero length invalidates it without discarding its allocation.
#[derive(Clone, Copy, Default)]
#[repr(C)]
pub struct Plan {
    /// First slot reserved in the plan pool.
    pub first: u32,
    /// Number of pool slots reserved for this record.
    pub cap: u32,
    /// Number of cached groups, or zero for an invalid plan.
    pub n: u32,
    /// Number of groups whose ordered position differs from their original position.
    pub moved: u32,
    /// Unmapped groups counted again when this plan is reused.
    pub unnamed: u32,
    /// Portable identity generation plus one, or zero with portable keys off.
    pub generation: u64,
}
