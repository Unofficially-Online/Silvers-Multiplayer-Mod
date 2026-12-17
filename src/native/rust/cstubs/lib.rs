//! Unit tests only (a dev-dependency of `engine`, never in the gate's library): one stand-in per C function the
//! core crate `x4` imports from the gate's C remainder, so `cargo test -p engine` links without the C unit. The list
//! is not kept by hand: build.rs reads every `unsafe extern "C"` block under x4/src and writes a stand-in for each
//! C-remainder name (`x4...` / `crypto_...`, minus labels the core defines in its own asm). A stand-in that is called
//! panics with its C name (the test binary then aborts: a test of pure logic never calls C); an argument-free C flag
//! (`fn x4c_row_widest() -> c_int`) answers 0, as a flag C never set.
//! The engine's own C imports (`c_api!` imports and `c_vars`) are stood in by the macro itself under `cfg(test)`.
//! mem_count's memory wrappers are the exception: on Windows they are Windows' own VirtualAlloc / VirtualFree (the
//! counting is C's), so a test can allocate a `RunTable`.
#![no_std]

include!(concat!(env!("OUT_DIR"), "/stubs.rs"));

/// The real memory calls behind the wrappers' stand-ins (Windows only).
#[cfg(windows)]
mod memory {
    use core::ffi::c_void;

    unsafe extern "system" {
        fn VirtualAlloc(address: *mut c_void, size: usize, kind: u32, protect: u32) -> *mut c_void;
        fn VirtualFree(address: *mut c_void, size: usize, kind: u32) -> i32;
    }

    /// Stand-in for C's `x4c_virtual_alloc` (unit tests only): Windows' VirtualAlloc, uncounted.
    ///
    /// # Safety
    /// As Windows' VirtualAlloc.
    #[unsafe(no_mangle)]
    pub unsafe extern "C" fn x4c_virtual_alloc(
        address: *mut c_void,
        size: usize,
        kind: u32,
        protect: u32,
    ) -> *mut c_void {
        // SAFETY: the caller's arguments go to Windows unchanged.
        unsafe { VirtualAlloc(address, size, kind, protect) }
    }

    /// Stand-in for C's `x4c_virtual_free` (unit tests only): Windows' VirtualFree, uncounted.
    ///
    /// # Safety
    /// As Windows' VirtualFree.
    #[unsafe(no_mangle)]
    pub unsafe extern "C" fn x4c_virtual_free(address: *mut c_void, size: usize, kind: u32) -> i32 {
        // SAFETY: as x4c_virtual_alloc.
        unsafe { VirtualFree(address, size, kind) }
    }
}
