//! View cameras' own numbers and the noted shot record (C's view_cameras/types.h).
use x4::Address;
use x4::c::c_int;

/// Noted shots and stand-in cameras at most (C's VCAM_MAX).
pub const MAX: usize = 8;
/// The stand-ins' place on the view page (C's VCAM_PAGE).
pub const PAGE: usize = 0x2000;
/// Bytes between two stand-in records on the view page (C's i * 0x1000u).
pub const RECORD_STRIDE: usize = 0x1000;
/// Bytes of a camera object, cleared for each stand-in (C's VCAM_SIZE; the shot allocates 0x940).
pub const SIZE: usize = 0x940;
/// Steps of a cutscene list walk at most (C's VCAM_LIST_MAX).
pub const LIST_MAX: u32 = 256;

/// A noted shot (C's vcam_t): written by the note on X4's shot thread, read by the latch.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Shot {
    /// The shot object.
    pub shot: Address,
    /// Its cutscene.
    pub cutscene: Address,
    /// The runtime ID of the anchor (the camera's anchor, or the shot's target).
    pub id: u64,
    /// The shot's target, the fallback anchor of the first latch (0: none).
    pub target: u64,
    /// The cutscene's ID when noted (a reused cutscene object has another).
    pub cutscene_id: c_int,
    /// The entry is in use.
    pub used: u8,
    /// The shot's end was noted.
    pub ended: u8,
    /// A latch has shown it.
    pub shown: u8,
    /// C's padding byte, zero as C's memset leaves it.
    pub pad: u8,
}

impl Shot {
    /// A free entry (C's memset to zero).
    pub const FREE: Self = Self {
        shot: Address::NULL,
        cutscene: Address::NULL,
        id: 0,
        target: 0,
        cutscene_id: 0,
        used: 0,
        ended: 0,
        shown: 0,
        pad: 0,
    };
}
