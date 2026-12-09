//! Pins: the X4 functions a module depends on still hold the bytes that were studied.
//!
//! A needs list goes through the C library's one `x4_require` (installed patch sites read as X4's own bytes; the
//! gate caches the hashes of bytes it saw at the module's pin buffer, so keep ONE buffer per module, as C does).
//! A single pinned range checked in place is `pin_ok` (C's `hash_ok(X4P(rva), size, sha)`).
use core::cell::UnsafeCell;

use crate::bridge;
use crate::facts::Function;
use crate::module::Needs;

/// A module's buffer for its pin checks (C: `static unsigned char pin_copy[N]`), at least as large as its largest
/// needed function: `static PINS: x4::PinBuffer<{ NEEDS.largest() }> = x4::PinBuffer::new();`.
#[repr(C, align(16))]
pub struct PinBuffer<const N: usize>(UnsafeCell<[u8; N]>);

// SAFETY: only `require` writes it, on the module's own thread rule (as C's static buffer).
unsafe impl<const N: usize> Sync for PinBuffer<N> {}

impl<const N: usize> PinBuffer<N> {
    /// A zeroed buffer.
    pub const fn new() -> Self {
        Self(UnsafeCell::new([0; N]))
    }
}

impl<const N: usize> Default for PinBuffer<N> {
    fn default() -> Self {
        Self::new()
    }
}

/// Every function of `needs` matches its pin (C's `x4_require(needs, count, copy, sizeof copy)`).
pub fn require<const K: usize, const N: usize>(
    needs: &'static Needs<K>,
    buffer: &'static PinBuffer<N>,
) -> bool {
    // SAFETY: the C function reads K facts and writes at most N bytes into the module's buffer.
    unsafe { bridge::x4c_require(needs.as_ptr(), K as u32, buffer.0.get().cast::<u8>(), N) != 0 }
}

/// One pinned range in place: C's `hash_ok(X4P(fact.rva), fact.size, fact.sha)` (installed sites read as X4's).
pub fn pin_ok(fact: &'static Function) -> bool {
    crate::mem::hash_ok_at(fact.address(), fact.size, fact.sha())
}

// SAFETY: the buffer's bytes are one UnsafeCell (C's x4_require writes them while Rust holds &PinBuffer).
unsafe impl<const N: usize> crate::c::IsCell for PinBuffer<N> {}
