//! The cut mark and the name table's sizes (diagnostics/status_row/types.h).

/// The end of a cut row, with C's 0 (SROW_MARK " ...CUT"; sizeof = 8).
pub const MARK: &[u8; 8] = b" ...CUT\0";
/// The methods whose cuts are named (SROW_NAMES).
pub const NAMES: usize = 16;
/// A method's name kept, with its 0 (SROW_NAME).
pub const NAME: usize = 48;
