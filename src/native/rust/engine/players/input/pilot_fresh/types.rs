//! What pilot fresh knows of pilot stock's ring of own records (C owns it; the seal writes the cursor part).
use x4::Cell;

/// Own records kept per capture tick (pilot stock's ring).
pub const RING: u64 = 64;
/// The longest record in bytes: a 43-byte head plus 31 events of 6 bytes.
pub const BYTES_MAX: usize = 229;
/// The record flag: its cursor values are X4's cursor steering outputs of the frame.
pub const FLAG_CURSOR: u8 = 2;
/// Where the cursor values start in a record, and how many bytes they are (three float32).
pub const CURSOR_AT: usize = 4;
/// The three cursor values in bytes.
pub const CURSOR_BYTES: usize = 12;
/// The byte of a record that holds its flags.
pub const FLAGS_AT: usize = 1;

/// One own record of pilot stock's ring (`pstk_local`): C's layout, every field a cell.
#[repr(C)]
pub struct Local {
    /// The capture tick.
    pub capture: Cell<u64>,
    /// The apply tick.
    pub apply: Cell<u64>,
    /// The record's length in bytes.
    pub length: Cell<u32>,
    /// 1 when the slot holds a record.
    pub used: Cell<u32>,
    /// The record.
    pub bytes: Cell<[u8; BYTES_MAX]>,
}
x4::cell_struct!(Local { capture, apply, length, used, bytes });
