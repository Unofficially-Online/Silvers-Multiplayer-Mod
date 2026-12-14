//! The permanent storage behind the engine's registered unwind records, under its single lock.
use crate::{Ptr, os};

use super::runtime::{Arena, Runtime, x4uw_unwind_reach};

const ARENAS: usize = 32;
const BYTES: usize = 65536;

/// Visit the lower address first at each allocation granularity, including zero when distance equals at.
fn allocate(close: *const u8) -> Option<*mut u8> {
    let at = close as usize & !(BYTES - 1);
    for distance in (BYTES..0x6000_0000).step_by(BYTES) {
        for address in [at.checked_sub(distance), Some(at.wrapping_add(distance))].into_iter().flatten() {
            // SAFETY: allocate fresh writable metadata through the unit's accounting wrapper.
            let memory = unsafe {
                os::VirtualAlloc(address as Ptr, BYTES, os::MEM_RESERVE | os::MEM_COMMIT, os::PAGE_READWRITE)
            };
            if memory.is_null() {
                continue;
            }
            if x4uw_unwind_reach(memory.cast(), close) != 0 {
                return Some(memory.cast());
            }
            // SAFETY: this allocation has never been handed to Windows as a table or used by a reader.
            unsafe { os::VirtualFree(memory, 0, os::MEM_RELEASE) };
        }
    }
    None
}

/// Search all live arenas for space before trying the first unused record exactly once.
pub(super) fn room(state: &Runtime, close: *const u8, length: u32) -> Option<*mut u8> {
    let bytes = length.wrapping_add(7) & !7;
    for i in 0..ARENAS {
        // SAFETY: the caller holds the registry lock. Only these permanent array records are inspected.
        unsafe {
            let arena = state.arenas.add(i);
            let at = (*arena).at;
            if !at.is_null() && x4uw_unwind_reach(at, close) != 0 {
                let used = (*arena).used;
                let end = used.wrapping_add(bytes);
                if end <= BYTES as u32 {
                    (*arena).used = end;
                    return Some(at.add(used as usize));
                }
            }
        }
    }
    for i in 0..ARENAS {
        let arena = state.arenas.wrapping_add(i);
        // SAFETY: as above, each indexed record is in the C array protected by the lock.
        if unsafe { (*arena).at.is_null() } {
            let at = allocate(close)?;
            // SAFETY: this unused record now owns the permanent allocation.
            unsafe { arena.write(Arena { at, used: bytes }) };
            return Some(at);
        }
    }
    None
}
