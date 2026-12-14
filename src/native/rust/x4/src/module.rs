//! The one module interface (agreed with the C library: x4mod_v1): a plain C-ABI record of entry points that a
//! Rust module exports exactly as a C module defines one, and the gate's registry calls alike.
use core::ffi::{c_char, c_int};

use crate::facts::Function;

/// The interface version in `abi`.
pub const ABI_V1: u32 = 1;
/// flags: arms on the frame thread (the MoveWorker).
pub const UI_THREAD: u32 = 1;
/// flags: arms before the first admitted frame only.
pub const BEFORE_FIRST_FRAME: u32 = 2;

/// x4mod_v1 (72 bytes on x64: four u32, two pointers, five function pointers; field order fixed, new fields only at the end of a new version).
#[repr(C)]
#[derive(Debug)]
pub struct ModuleV1 {
    pub abi: u32,
    pub flags: u32,
    /// The gate's finish() code when `on_tick` or `owned` fails.
    pub stop_reason: u32,
    pub need_count: u32,
    /// "view_points": its status row is "view_points_status".
    pub name: *const c_char,
    /// The X4 functions the module requires (x4_require checks their pins before install).
    pub needs: *const *const Function,
    pub install: extern "C" fn(c_int) -> c_int,
    pub on_tick: extern "C" fn(u64) -> c_int,
    pub owned: extern "C" fn() -> c_int,
    pub status: extern "C" fn(*mut c_char, usize) -> c_int,
    pub restore: extern "C" fn(),
}

// SAFETY: immutable data: function pointers and pointers into 'static tables.
unsafe impl Sync for ModuleV1 {}

/// A needs list as C takes it (`const x4_function *const *`).
#[repr(transparent)]
pub struct Needs<const N: usize>(pub [&'static Function; N]);

impl<const N: usize> Needs<N> {
    /// The list's address and length for a ModuleV1.
    pub const fn as_ptr(&'static self) -> *const *const Function {
        (&raw const self.0).cast()
    }

    /// The largest pinned size: the pin buffer this list needs (`x4::PinBuffer<{ NEEDS.largest() }>`).
    pub const fn largest(&self) -> usize {
        let mut largest = 0usize;
        let mut i = 0;
        while i < N {
            if self.0[i].size as usize > largest {
                largest = self.0[i].size as usize;
            }
            i += 1;
        }
        largest
    }
}

const _: () = assert!(size_of::<ModuleV1>() == 72);
