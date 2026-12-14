//! Allocation and constructor sites in the order used by the solver's binary search.
use x4::state::CText;

mod table;

pub use table::SITES;

/// One row of the generated table (C's anonymous sinit_sites record).
#[derive(Clone, Copy)]
pub struct Site {
    /// The call after the allocation with the block in rcx (the constructor or, inline, the allocation).
    pub call: u32,
    /// The allocation's call (0: an in-place solver, whose call is the constructor's).
    pub alloc: u32,
    /// The constructor (0: built inline).
    pub ctor: u32,
    /// The block's size.
    pub size: u32,
    /// The pinned window's first byte: from the size load to the end of the call.
    pub window: u32,
    /// The window's length.
    pub wsize: u8,
    /// The family.
    pub cat: u8,
    /// The window's SHA-256 with both original calls (64 hex digits, C's string).
    pub sha: CText,
}
