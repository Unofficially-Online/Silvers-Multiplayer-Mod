//! Page ownership, access and the bounds of a single byte comparison.
use ::x4::Address;

use super::c_api;

/// Size of the gate's shared page in bytes.
pub const PAGE_BYTES: usize = 4096;
/// Largest recipe on the shared page.
pub const MAX_SLOT_BYTES: usize = 320;
/// A committed region in the Windows memory map.
pub const COMMITTED: u32 = 0x1000;
/// Exactly execute and read access, without modifiers.
pub const EXECUTE_READ: u32 = 0x20;

pub use ::x4::thunk::types::PageInfo;

/// The page starts its allocation and its whole range is committed and execute-read.
pub fn page_rx(page: Address) -> bool {
    if page == Address::NULL {
        return false;
    }
    let Some(info) = c_api::query(page) else {
        return false;
    };
    info.state == COMMITTED
        && info.protect == EXECUTE_READ
        && info.allocation == page
        && info.base == page
        && info.size >= PAGE_BYTES
}

/// Check the range and the current page before reading any of the caller's expected bytes.
pub fn matches(offset: u32, size: usize, compare: impl FnOnce(&[u8]) -> bool) -> bool {
    let start = offset as usize;
    if size == 0 || start > PAGE_BYTES || size > PAGE_BYTES - start || !page_rx(c_api::page()) {
        return false;
    }
    let mut actual = [0; PAGE_BYTES];
    c_api::read_slot(offset, &mut actual[..size]) && compare(&actual[..size])
}
