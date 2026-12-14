//! Immutable records of the gate's generated build table.
use ::x4::Address;
use ::x4::state::CText;

/// Return the first row past the lower group, keeping C's midpoint and comparison order.
pub fn lower_bound<T>(rows: &[T], before: impl Fn(&T) -> bool) -> usize {
    let (mut lo, mut hi) = (0, rows.len());
    while lo < hi {
        let mid = (lo + hi) / 2;
        if before(&rows[mid]) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    lo
}

/// Half-open interval and its signed translation.
#[repr(C)]
pub struct Segment {
    /// First included RVA.
    pub start: u32,
    /// First excluded RVA.
    pub end: u32,
    /// Translation from the searched ordering to the other ordering.
    pub delta: i32,
}

/// A hash that changed between certified images.
#[repr(C)]
pub struct Pin {
    /// Start of the pinned region.
    pub rva: u32,
    /// Byte length of the region.
    pub length: u32,
    /// Original SHA-256.
    pub sha900: CText,
    /// Equivalent hash for this build.
    pub sha: CText,
}

/// An original byte sequence and its equivalent in a later build.
#[repr(C)]
pub struct Bytes {
    /// Start of the region in the original image.
    pub rva: u32,
    /// Length of both sequences.
    pub length: u32,
    /// Bytes used for the original image.
    pub bytes900: Address,
    /// Bytes used for this build.
    pub bytes: Address,
}
