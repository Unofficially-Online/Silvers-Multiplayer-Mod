//! The arming bits, limits and one observation under the worker's ready lock.
use x4::data::gravidar;

/// Admit only a worker starting at the expected cursor.
pub const CURSOR: u32 = 1;
/// Keep the disabled worker busy across the first load.
pub const HOLD: u32 = 2;
/// Run each pass over sectors in portable order.
pub const ORDER: u32 = 4;
/// A list larger than this cannot be a Gravidar sector list.
pub const ENTRIES: usize = 0x10_0000;
/// Slots in each scratch table used to permute and restore a pass.
pub const CAPACITY: usize = 4096;
/// One whole record moves with the sector.
pub const STRIDE: usize = gravidar::SECTOR_ENTRY_SIZE as usize;
/// At most the top 64 KiB of the worker stack, in words.
pub const WORDS: usize = 8192;
/// FNV-1a basis shared by the sector and cursor digests.
pub const BASIS: u64 = 0xcbf2_9ce4_8422_2325;
/// FNV-1a prime.
pub const PRIME: u64 = 0x100_0000_01b3;

/// A checked pass boundary. Prior is zero unless this read cleared a nonzero cursor.
pub struct Sample {
    /// The cursor in the worker frame after any requested reset.
    pub cursor: u64,
    /// Number of complete entries in the sector list.
    pub count: u64,
    /// The enable word observed under the ready lock.
    pub enabled: u32,
    /// The displaced cursor, or zero when this sample left it in place.
    pub prior: u64,
}

/// What may happen to an idle worker during this observation.
#[derive(PartialEq, Eq)]
pub enum Mode {
    /// Observe without changing the worker.
    Read,
    /// Clear the cursor even if the worker is enabled.
    Zero,
    /// Clear the cursor only while the worker is disabled.
    ZeroDisabled,
    /// Clear the cursor of a disabled worker and mark it busy until release.
    HoldDisabled,
}

/// The caller distinguishes an active pass from a failed read.
pub enum Unavailable {
    /// The worker has not returned to idle.
    Busy,
    /// The frame, cursor, list or enable word could not be validated.
    Unreadable,
}
