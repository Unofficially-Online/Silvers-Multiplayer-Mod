//! C-ABI adapters: a module's exported functions receive C's pointers (out-parameters, buffers, strings); these
//! turn them into Rust values. Each trusts the C prototype's contract (a buffer of the stated size, a
//! NUL-terminated string), exactly as the C function it replaces trusted its caller. Null is handled.
use core::ffi::{CStr, c_char};

/// Write `value` through a C out-parameter (nothing for null).
#[inline]
pub fn put<T>(out: *mut T, value: T) {
    if !out.is_null() {
        // SAFETY: a C out-parameter of type T (the prototype's contract).
        unsafe { out.write_unaligned(value) }
    }
}

/// Read a C in/out parameter (T's default for null).
#[inline]
pub fn get<T: Copy + Default>(at: *const T) -> T {
    if at.is_null() {
        return T::default();
    }
    // SAFETY: a C parameter pointing at a T (the prototype's contract).
    unsafe { at.read_unaligned() }
}

/// A C input buffer of `len` elements (empty for null or 0).
#[inline]
pub fn slice<'a, T>(at: *const T, len: usize) -> &'a [T] {
    if at.is_null() || len == 0 {
        return &[];
    }
    // SAFETY: a C buffer of `len` elements, live for the call (the prototype's contract).
    unsafe { core::slice::from_raw_parts(at, len) }
}

/// A C output buffer of `len` elements (empty for null or 0).
#[inline]
pub fn slice_mut<'a, T>(at: *mut T, len: usize) -> &'a mut [T] {
    if at.is_null() || len == 0 {
        return &mut [];
    }
    // SAFETY: a writable C buffer of `len` elements, live for the call (the prototype's contract).
    unsafe { core::slice::from_raw_parts_mut(at, len) }
}

/// A C string's bytes (None for null).
#[inline]
pub fn cstr<'a>(at: *const c_char) -> Option<&'a [u8]> {
    if at.is_null() {
        return None;
    }
    // SAFETY: a NUL-terminated C string, live for the call (the prototype's contract).
    Some(unsafe { CStr::from_ptr(at) }.to_bytes())
}
