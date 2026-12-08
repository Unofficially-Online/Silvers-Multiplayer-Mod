//! The gate's locks: a Windows CRITICAL_SECTION (recursive), shared with C by name.
//!
//! A section held while X4's code runs below us must be left even when an SEH exception unwinds through (C's
//! __try/__finally). Rust has no SEH; `Lock::with` runs the body inside the C core's one-line __try/__finally
//! shell (x4c_call_locked), so the lock is released exactly as in C.
use core::cell::UnsafeCell;
use core::ffi::{c_int, c_void};

use crate::bridge;
use crate::os::{EnterCriticalSection, InitializeCriticalSection, LeaveCriticalSection};

/// A CRITICAL_SECTION's 40 bytes, 16-aligned (see Global) (C declares it `extern CRITICAL_SECTION name;`).
#[repr(C, align(16))]
pub struct Lock(UnsafeCell<[u8; 40]>);

// SAFETY: a CRITICAL_SECTION is made to be shared between threads; Windows serializes access.
unsafe impl Sync for Lock {}

impl Lock {
    /// Zeroed, not initialized (C's static CRITICAL_SECTION).
    pub const fn new() -> Self {
        Self(UnsafeCell::new([0; 40]))
    }

    fn raw(&self) -> *mut c_void {
        self.0.get().cast()
    }

    /// InitializeCriticalSection (once, before any use).
    pub fn init(&self) {
        // SAFETY: our own 40-byte, 8-aligned storage.
        unsafe { InitializeCriticalSection(self.raw()) }
    }

    /// Enter and leave around `body`; the leave also runs when an SEH exception unwinds through `body`.
    pub fn with<R: Copy + Default, F: FnOnce() -> R>(&self, body: F) -> R {
        struct Call<F, R> {
            body: Option<F>,
            result: R,
        }
        extern "C" fn trampoline<F: FnOnce() -> R, R>(context: *mut c_void) -> c_int {
            // SAFETY: context is the &mut Call the caller below passes, live for the whole C call.
            let call = unsafe { &mut *context.cast::<Call<F, R>>() };
            if let Some(body) = call.body.take() {
                call.result = body();
            }
            0
        }
        let mut call = Call { body: Some(body), result: R::default() };
        // SAFETY: the C shell enters the section, calls trampoline(&mut call) inside __try, leaves in __finally.
        unsafe {
            bridge::x4c_call_locked(self.raw(), trampoline::<F, R>, (&raw mut call).cast());
        }
        call.result
    }

    /// Enter and leave around `body` without the SEH shell (for bodies that never run X4's code).
    pub fn plain<R>(&self, body: impl FnOnce() -> R) -> R {
        // SAFETY: an initialized section (the module initializes it before arming).
        unsafe { EnterCriticalSection(self.raw()) };
        let result = body();
        // SAFETY: as above, entered just now by this thread.
        unsafe { LeaveCriticalSection(self.raw()) };
        result
    }
}

impl Default for Lock {
    fn default() -> Self {
        Self::new()
    }
}
