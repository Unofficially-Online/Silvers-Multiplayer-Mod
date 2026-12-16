//! SHA-256 by Windows' BCrypt, as world_hash's C makes it: one algorithm provider opened once, reusable hash
//! objects (BCRYPT_HASH_REUSABLE_FLAG) fed by BCryptHashData and read by BCryptFinishHash, which readies the object
//! for the next stream. Handles are kept in state as C keeps its BCRYPT_*_HANDLE (`Cell<Option<..>>`, None = NULL).
use core::ffi::c_void;
use core::ptr::NonNull;

const BCRYPT_HASH_REUSABLE_FLAG: u32 = 0x20;

#[cfg(windows)]
unsafe extern "system" {
    fn BCryptOpenAlgorithmProvider(
        algorithm: *mut *mut c_void,
        id: *const u16,
        implementation: *const u16,
        flags: u32,
    ) -> i32;
    fn BCryptCloseAlgorithmProvider(algorithm: *mut c_void, flags: u32) -> i32;
    fn BCryptCreateHash(
        algorithm: *mut c_void,
        hash: *mut *mut c_void,
        object: *mut u8,
        object_length: u32,
        secret: *mut u8,
        secret_length: u32,
        flags: u32,
    ) -> i32;
    fn BCryptHashData(hash: *mut c_void, data: *const u8, length: u32, flags: u32) -> i32;
    fn BCryptFinishHash(hash: *mut c_void, out: *mut u8, length: u32, flags: u32) -> i32;
    fn BCryptDestroyHash(hash: *mut c_void) -> i32;
}
#[cfg(not(windows))]
use crate::platform::win32::{
    BCryptCloseAlgorithmProvider, BCryptCreateHash, BCryptDestroyHash, BCryptFinishHash, BCryptHashData,
    BCryptOpenAlgorithmProvider,
};

/// BCRYPT_SHA256_ALGORITHM, L"SHA256".
const SHA256: [u16; 7] = [b'S' as u16, b'H' as u16, b'A' as u16, b'2' as u16, b'5' as u16, b'6' as u16, 0];

/// The SHA-256 algorithm provider (C's `BCRYPT_ALG_HANDLE`).
#[repr(transparent)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Sha256Algorithm(NonNull<c_void>);

/// A reusable SHA-256 hash object (C's `BCRYPT_HASH_HANDLE` made with BCRYPT_HASH_REUSABLE_FLAG).
#[repr(transparent)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Sha256Hash(NonNull<c_void>);

// SAFETY: both are transparent non-null pointers, so their Option is C's handle with None as NULL.
unsafe impl crate::c::SameLayout<*mut c_void> for Option<Sha256Algorithm> {}
// SAFETY: as above.
unsafe impl crate::c::SameLayout<*mut c_void> for Option<Sha256Hash> {}
// SAFETY: an array of those is C's array of handles (world_hash's `BCRYPT_HASH_HANDLE world_sha_roots[4]`).
unsafe impl<const N: usize> crate::c::SameLayout<[*mut c_void; N]> for [Option<Sha256Hash>; N] {}

impl Sha256Algorithm {
    /// C's `BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, NULL, 0) >= 0`: the provider, None
    /// when BCrypt refused.
    pub fn open() -> Option<Sha256Algorithm> {
        let mut algorithm = core::ptr::null_mut();
        // SAFETY: an out-parameter on the stack and a NUL-terminated algorithm name.
        let status =
            unsafe { BCryptOpenAlgorithmProvider(&mut algorithm, SHA256.as_ptr(), core::ptr::null(), 0) };
        if status < 0 {
            return None;
        }
        NonNull::new(algorithm).map(Sha256Algorithm)
    }

    /// C's `BCryptCreateHash(algorithm, &hash, NULL, 0, NULL, 0, BCRYPT_HASH_REUSABLE_FLAG) >= 0`: a reusable
    /// hash object, None when BCrypt refused.
    pub fn create_hash(self) -> Option<Sha256Hash> {
        self.create_hash_flags(BCRYPT_HASH_REUSABLE_FLAG)
    }

    /// C's `BCryptCreateHash(algorithm, &hash, NULL, 0, NULL, 0, 0) >= 0`: a one-stream hash object (finished
    /// once, then destroyed), None when BCrypt refused.
    pub fn create_hash_once(self) -> Option<Sha256Hash> {
        self.create_hash_flags(0)
    }

    /// BCryptCreateHash with BCrypt's own object memory, no secret and `flags`.
    fn create_hash_flags(self, flags: u32) -> Option<Sha256Hash> {
        let mut hash = core::ptr::null_mut();
        // SAFETY: an open provider, an out-parameter on the stack, BCrypt's own object memory (NULL, 0).
        let status = unsafe {
            BCryptCreateHash(
                self.0.as_ptr(),
                &mut hash,
                core::ptr::null_mut(),
                0,
                core::ptr::null_mut(),
                0,
                flags,
            )
        };
        if status < 0 {
            return None;
        }
        NonNull::new(hash).map(Sha256Hash)
    }

    /// C's `BCryptCloseAlgorithmProvider(algorithm, 0)`: true when it closed. Destroy its hashes first.
    pub fn close(self) -> bool {
        // SAFETY: a provider `open` gave; it must not be used afterwards.
        unsafe { BCryptCloseAlgorithmProvider(self.0.as_ptr(), 0) >= 0 }
    }
}

impl Sha256Hash {
    /// C's `BCryptHashData(hash, data, length, 0) >= 0`: the bytes fed into the stream (false for more than
    /// 4 GiB - 1 at once, which C's ULONG cannot say).
    pub fn update(self, data: &[u8]) -> bool {
        let Ok(length) = u32::try_from(data.len()) else {
            return false;
        };
        // SAFETY: a live hash object and `length` readable bytes.
        unsafe { BCryptHashData(self.0.as_ptr(), data.as_ptr(), length, 0) >= 0 }
    }

    /// C's `BCryptFinishHash(hash, out, 32, 0) >= 0`: the stream's digest in `out`; the object is ready for the
    /// next stream (reusable).
    pub fn finish(self, out: &mut [u8; 32]) -> bool {
        // SAFETY: a live hash object and 32 writable bytes.
        unsafe { BCryptFinishHash(self.0.as_ptr(), out.as_mut_ptr(), 32, 0) >= 0 }
    }

    /// C's `BCryptDestroyHash(hash)`: true when it was destroyed. The object must not be used afterwards.
    pub fn destroy(self) -> bool {
        // SAFETY: a hash object `create_hash` gave.
        unsafe { BCryptDestroyHash(self.0.as_ptr()) >= 0 }
    }
}
