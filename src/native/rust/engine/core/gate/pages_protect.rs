//! Function coverage's marked pages: each page that holds a mark is made writable once while the window
//! lasts (its old protection kept in C's cov_pages / cov_page_old), and every one is put back at the end.
//! VirtualProtect and FlushInstructionCache are asked of C (the unit's code_protect; a test redirects them).
use super::c_api;
use super::types::{COV_PAGES, PAGE_EXECUTE_READWRITE};

/// A page's size.
const PAGE: usize = 0x1000;

/// C's cov_flush: the instruction cache over the byte at `address` (after a mark or its undo).
pub fn flush(address: usize) {
    c_api::instructions_flush(address);
}

/// C's cov_page_open: the page of `address` is writable (now or already); false when the page list is full
/// or VirtualProtect refused.
pub fn page_open(address: usize) -> bool {
    let page = address & !(PAGE - 1);
    let count = c_api::cov_page_count.get();
    if (0..count).any(|i| c_api::page_at(i) == page) {
        return true;
    }
    if count >= COV_PAGES {
        return false;
    }
    let Some(old) = c_api::protect(page, PAGE_EXECUTE_READWRITE) else {
        return false;
    };
    c_api::page_keep(count, page, old);
    c_api::cov_page_count.set(count + 1);
    true
}

/// C's cov_pages_close: every opened page back to its old protection (all are tried); the list is emptied.
pub fn pages_close() -> bool {
    let mut ok = true;
    for i in 0..c_api::cov_page_count.get() {
        if c_api::protect(c_api::page_at(i), c_api::page_old(i)).is_none() {
            ok = false;
        }
    }
    c_api::cov_page_count.set(0);
    ok
}
