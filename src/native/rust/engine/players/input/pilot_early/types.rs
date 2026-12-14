//! The ledger's rows and the blob's numbers (C: pilot_early/types.h, pilot_early.h).

/// Ledger rows, by tick % ROWS (PEARLY_ROWS).
pub const ROWS: usize = 64;
/// The input blob's first byte in the sectioned form.
pub const BLOB_FORM: u8 = 0x4d;
/// Its version byte.
pub const BLOB_VERSION: u8 = 1;
/// A section of a pilot stock record.
pub const SECTION_STOCK: u8 = 0x53;
/// A section of UI events.
pub const SECTION_UI: u8 = 0x55;
/// The most bytes one client's blob takes here (C's unsigned char b[256]).
pub const BLOB_BYTES: usize = 256;

/// One tick's ledger (C: pearly_row), C's padding as a zero field.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct LedgerRow {
    /// The tick.
    pub tick: u64,
    /// The ledger's hash at it.
    pub hash: u32,
    /// C's padding at the end.
    pub pad: [u8; 4],
}

impl LedgerRow {
    /// An empty row (C's zeroed static).
    pub const ZERO: LedgerRow = LedgerRow { tick: 0, hash: 0, pad: [0; 4] };
}
