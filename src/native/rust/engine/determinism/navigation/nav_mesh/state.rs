//! The main thread checks one pin at a time. All externally named storage stays in C.
use x4::Cell;

/// Space for the largest pinned body.
#[repr(C, align(16))]
pub struct State {
    /// Scratch bytes used to reconstruct one original pinned block.
    pub copy: Cell<[u8; 0xd80]>,
}

/// Reuse the same verification buffer across joins.
pub static STATE: State = State { copy: Cell::new([0; 0xd80]) };
