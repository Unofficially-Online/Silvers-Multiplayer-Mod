//! Reads of X4 memory for every module: a fault fails the read, and the bytes come back as X4's original
//! ones (the original-byte view under other modules' code patches). Small reads take a guarded copy, large
//! ones (or all with native_gate_fast_reads off) a counted ReadProcessMemory; both are asked of C.
use core::sync::atomic::Ordering;

use x4::Address;

use super::c_api;
use super::state;
use super::types::{EXCEPTION_ACCESS_VIOLATION, EXCEPTION_GUARD_PAGE, READ_LOCAL_FAST_MAX};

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
    if source.is_null() || !c_api::sample_guarded(source, dest) {
        return false;
    }
    c_api::patch_view_in_place(source, dest);
    true
}

/// C's crash_note_guarded: an access violation or guard page inside a guarded read (this thread's depth, reads.h)
/// is that read's to handle; counted, and true, so the crash note keeps its budgets for other faults.
pub fn crash_note_guarded(code: u32) -> bool {
    let guarded_fault = code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_GUARD_PAGE;
    if c_api::crash_note_guard_depth.get() != 0 && guarded_fault {
        state::CRASH_NOTE_GUARDED_COUNT.fetch_add(1, Ordering::SeqCst);
        return true;
    }
    false
}
