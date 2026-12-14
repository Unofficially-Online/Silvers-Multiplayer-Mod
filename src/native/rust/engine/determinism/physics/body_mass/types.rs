//! Body mass's reader type and its census record (C's body_mass/types.h).
use core::ffi::{c_int, c_void};

/// The caller's checked reader (C's body_mass_read_fn): source, destination, bytes; 0 when it failed.
pub type ReadFn = extern "C" fn(*const c_void, *mut c_void, usize) -> c_int;
/// The inverse-inertia and rotation words the fallback test compares.
pub const FALLBACK_WORDS: usize = 8;
/// The interface's offset in the physics system on Windows (C's literal 0x1b8u).
pub const IFACE_OFFSET: u32 = 0x1b8;

/// The census (C's body_mass_census_t): a caller's local record.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Census {
    /// All bodies of the manager.
    pub bodies: u64,
    /// The dynamic ones.
    pub dynamic: u64,
    /// Dynamic bodies of X4's defined-mass shape whose mass was fixed at creation.
    pub seen: u64,
    /// Of those seen: with the sphere fallback for their own mass.
    pub fallback: u64,
    /// Of those seen: without it.
    pub differ: u64,
    /// Bodies of that shape whose mass follows their parts (not compared).
    pub updated: u64,
    /// Bodies whose words could not be read.
    pub unreadable: u64,
}
