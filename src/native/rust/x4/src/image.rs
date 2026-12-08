//! X4's image: 9.00 RVAs (what the facts and the sources name) and their addresses in the running build.
//!
//! The map itself is the C gate's (x4/builds.h with the generated build table): one implementation, reached
//! through the bridge. These are the Rust spellings of X4P, X4B, X4R, X4RB and X4REL.
use crate::bridge;

/// The image's size in X4 9.00 (end of the last section); addresses at or past it are not X4's code or data.
pub const IMAGE_SPAN: u32 = crate::generated::image::rva::END;

/// The image base (or a test's stand-in for it); null before the gate verified X4.
#[inline]
pub fn base() -> *mut u8 {
    // SAFETY: a plain getter of a C static.
    unsafe { bridge::x4c_image() }
}

/// The running build's RVA of a 9.00 RVA.
#[inline]
pub fn rva(rva900: u32) -> usize {
    // SAFETY: a pure function of the build table.
    unsafe { bridge::x4c_rva(rva900 as usize) }
}

/// The 9.00 RVA of a running build's RVA (X4_NO_RVA when the 9.00 image has no counterpart).
#[inline]
pub fn rva900(rva_now: usize) -> usize {
    // SAFETY: a pure function of the build table.
    unsafe { bridge::x4c_rva900(rva_now) }
}

/// X4P: the address of a 9.00 RVA in the running image.
#[inline]
pub fn p(rva900: u32) -> *mut u8 {
    base().wrapping_add(rva(rva900))
}

/// X4B: the address of a 9.00 RVA in an image stand-in at `base`.
#[inline]
pub fn b(base: *const u8, rva900: u32) -> *const u8 {
    base.wrapping_add(rva(rva900))
}

/// X4R: the 9.00 RVA of an address in the image (as C, the difference is taken whatever the pointer).
#[inline]
pub fn r(pointer: *const u8) -> u32 {
    rva900((pointer as usize).wrapping_sub(base() as usize)) as u32
}

/// X4REL: the 9.00 RVA a rel32 reaches, `end` the 9.00 RVA of the instruction's end.
#[inline]
pub fn rel(end900: u32, rel32: i32) -> u32 {
    rva900((rva(end900) as i64).wrapping_add(i64::from(rel32)) as usize) as u32
}

/// Inside the image: base <= pointer < X4P(IMAGE_SPAN).
#[inline]
pub fn contains(pointer: *const u8) -> bool {
    pointer >= base().cast_const() && pointer < p(IMAGE_SPAN).cast_const()
}
