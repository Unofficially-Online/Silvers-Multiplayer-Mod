//! This thread's return addresses: the gate's own stack walk (x4/unwind.h unwind_capture, which walks through
//! the gate's stub pages where RtlCaptureStackBackTrace stops), reached through the bridge.
use core::ffi::c_void;

use crate::{bridge, image};

/// Up to `frames.len()` return addresses, `skip` frames above the caller left out; the count found.
#[inline(always)]
pub fn capture(skip: u32, frames: &mut [*mut c_void]) -> usize {
    // SAFETY: frames is a live buffer of frames.len() pointers.
    unsafe { bridge::x4c_unwind_capture(skip, frames.len() as u32, frames.as_mut_ptr()) as usize }
}

/// The 9.00 RVAs of the image's frames among `raw`, innermost first, into `out`; the count.
pub fn image_rvas(raw: &[*mut c_void], out: &mut [u32]) -> usize {
    let mut n = 0;
    for &frame in raw {
        let p = frame.cast::<u8>().cast_const();
        if !image::contains(p) {
            continue;
        }
        out[n] = image::r(p);
        n += 1;
    }
    n
}

/// The largest stack window a module takes (frames).
pub const WINDOW_MAX: usize = 64;

/// unwind_capture of `out.len()` frames (at most WINDOW_MAX), `skip` frames above the caller left out; the image's
/// ones as 9.00 RVAs into `out`, innermost first; the count. Inlined into the caller: the skip counts its frames.
#[inline(always)]
pub fn capture_rvas(skip: u32, out: &mut [u32]) -> usize {
    let mut raw = [core::ptr::null_mut::<c_void>(); WINDOW_MAX];
    let take = out.len().min(WINDOW_MAX);
    let found = capture(skip, &mut raw[..take]);
    image_rvas(&raw[..found], out)
}

/// As `capture_rvas`, by RtlCaptureStackBackTrace (which stops at the gate's stub pages).
#[inline(always)]
pub fn unwind_rvas(skip: u32, out: &mut [u32]) -> usize {
    let mut raw = [core::ptr::null_mut::<c_void>(); WINDOW_MAX];
    let take = out.len().min(WINDOW_MAX);
    let found = crate::os::capture_rtl(skip, &mut raw[..take]);
    image_rvas(&raw[..found], out)
}
