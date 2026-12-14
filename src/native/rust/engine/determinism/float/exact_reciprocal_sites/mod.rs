//! Ordered reciprocal windows and their instruction records for the shared emitter.
mod table;

pub use table::{REWRITTEN, WINDOWS};

/// A single instruction in a window, including any RIP-relative displacement.
#[repr(C)]
pub struct Instruction {
    /// Offset from the beginning of the window.
    pub offset: u8,
    /// Original instruction length in bytes.
    pub length: u8,
    /// Copy, reciprocal, reciprocal square root or one half of a recognized chain.
    pub kind: u8,
    /// Displacement offset within the instruction, zero when absent.
    pub rip: u8,
}

impl Instruction {
    /// An unused slot in the C initializer.
    const EMPTY: Self = Self { offset: 0, length: 0, kind: 0, rip: 0 };
}

/// One window with the same layout as the shared emitter's xrcp_window.
#[repr(C)]
pub struct Window {
    /// First byte of this window in the original build.
    pub rva: u32,
    /// Length of the whole window in bytes.
    pub length: u8,
    /// Number of occupied instruction slots.
    pub count: u8,
    /// FNV-1a of the original bytes.
    pub digest: u64,
    /// Instructions in execution order, followed by the unused slots.
    pub insn: [Instruction; 4],
}
