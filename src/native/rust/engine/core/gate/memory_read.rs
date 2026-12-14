//! Reads of X4 memory for every module: a fault fails the read, and the bytes come back as X4's original
//! ones (the original-byte view under other modules' code patches). Small reads take a guarded copy, large
//! ones (or all with native_gate_fast_reads off) a counted ReadProcessMemory; both are asked of C.
use x4::Address;
use x4::guard;

use super::c_api;
use super::types::READ_LOCAL_FAST_MAX;

/// C's read_local: `dest.len()` bytes at `source`; false when any of them could not be read.
pub fn read_local(source: Address, dest: &mut [u8]) -> bool {
    let read = if c_api::read_local_fast.get() != 0 && dest.len() <= READ_LOCAL_FAST_MAX {
        !source.is_null() && c_api::copy_guarded(source, dest)
    } else {
        // Counted before the source is looked at, as C counts it (the probe's reads=).
        c_api::read_local_calls.set(c_api::read_local_calls.get().wrapping_add(1));
        !source.is_null() && c_api::process_memory_read(source, dest)
    };
    if read {
        c_api::patch_view_in_place(source, dest);
    }
    read
}

/// C's sample_read (the probe's per-tick samplers): always a guarded copy, of which only an access violation
/// fails.
pub fn sample_read(source: Address, dest: &mut [u8]) -> bool {
    if source.is_null() || !guard::catch_copy(dest, source) {
        return false;
    }
    c_api::patch_view_in_place(source, dest);
    true
}
