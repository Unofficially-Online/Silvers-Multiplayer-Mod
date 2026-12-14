//! The Windows operations behind the engine's page and byte checks.
use crate::{Address, Ptr, os};

use super::types::PageInfo;

type Read = unsafe extern "system" fn(Ptr, *const u8, *mut u8, usize, *mut usize) -> i32;

/// Return the five fields of a successful VirtualQuery, leaving the result alone on failure.
#[unsafe(no_mangle)]
extern "C" fn thunk_query_page(page: *const u8, out: *mut PageInfo) -> i32 {
    let Some((_, info)) = os::query_region(page as usize) else {
        return 0;
    };
    let result = PageInfo {
        state: info.state,
        protect: info.protect,
        allocation: Address::new(info.allocation_base),
        base: Address::new(info.base),
        size: info.region,
    };
    // SAFETY: the page checker supplies a local PageInfo for this call only.
    unsafe { out.write(result) };
    1
}

/// Use the page pointer supplied anew after validation and the unit's ReadProcessMemory.
#[unsafe(no_mangle)]
extern "C" fn x4b5_copy_slot(
    read: Read,
    page: *const u8,
    offset: u32,
    out: *mut u8,
    size: usize,
    copied: *mut usize,
) -> i32 {
    // SAFETY: the caller checked the slot bounds and supplies a local buffer and byte count.
    unsafe { read(os::GetCurrentProcess(), page.wrapping_add(offset as usize), out, size, copied) }
}
