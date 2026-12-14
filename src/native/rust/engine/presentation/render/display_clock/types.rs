//! The display clock's named draws, the effect draw slot's users and the stub's size.
use core::ffi::c_uint;

/// The effect draw (DCLK_EFFECT).
pub const SITE_EFFECT: c_uint = 0;
/// The glow draw (DCLK_GLOW).
pub const SITE_GLOW: c_uint = 1;
/// The named draws (DCLK_SITES).
pub const SITES: usize = 2;
/// The fx clock diagnostic holds the effect draw slot (FXC_DRAW_USER_FX).
pub const USER_FX: c_uint = 1;
/// The display clock holds the effect draw slot (FXC_DRAW_USER_CLOCK).
pub const USER_CLOCK: c_uint = 2;
/// Our stub page's bytes (C's VirtualAlloc of 0x1000).
pub const PAGE_BYTES: usize = 0x1000;
/// The bytes of `call rel32` at the patched site.
pub const CALL_BYTES: usize = 5;
