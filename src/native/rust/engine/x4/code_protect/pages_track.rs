//! Queries and writer counts for the C page table, always under the gate's reentrant lock.
use super::access_check::{PAGE, RUN, WRITE, with_run};
use super::c_api;

/// Maximum number of pages with an active writer record.
pub const PAGES: u32 = 4096;
/// Number of raised requests retained for the status row.
pub const KEPT: usize = 4;

/// Find the first record for a page, retaining the table's swap-remove order.
pub fn find(page: usize) -> Option<u32> {
    (0..c_api::count()).find(|&i| c_api::page_at(i) == page)
}

/// Any executable or tracked page selects the writer policy. A failed query selects passthrough.
pub fn any_runs(first: usize, last: usize) -> Option<bool> {
    let mut page = first;
    loop {
        let (protect, end) = c_api::query(page)?;
        if protect & RUN != 0 {
            return Some(true);
        }
        let mut p = page;
        while p < end && p <= last {
            if find(p).is_some() {
                return Some(true);
            }
            p = p.wrapping_add(PAGE);
        }
        if end > last || end <= page {
            return Some(false);
        }
        page = end;
    }
}

/// Record only the first raised requests, before trying the requested change.
fn raised(page: usize, caller: usize) {
    let n = c_api::bump_raised();
    if n <= KEPT as i64 {
        let i = n.wrapping_sub(1) as u32;
        c_api::save_page(i, page);
        c_api::save_caller(i, caller);
    }
}

/// A joining writer sees the original protection held by the first one.
fn join(i: u32, page: usize, protect: u32, was: u32) -> Option<u32> {
    if was & WRITE == 0 || was & RUN == 0 {
        c_api::set(page, with_run(protect))?;
    }
    let original = c_api::original(i);
    c_api::add_writer(i);
    c_api::joined();
    if c_api::writers(i) > c_api::maximum() {
        c_api::set_maximum(c_api::writers(i));
    }
    Some(original)
}

/// Do not allocate a record for an already writable page or when the table is full.
fn open(page: usize, protect: u32, was: u32) -> Option<u32> {
    let untracked = was & WRITE != 0 || c_api::count() >= PAGES;
    c_api::set(page, with_run(protect))?;
    if untracked {
        c_api::untracked();
    } else {
        let i = c_api::reserve();
        c_api::set_page(i, page);
        c_api::set_original(i, was);
        c_api::set_writers(i, 1);
        c_api::opened();
        if c_api::maximum() == 0 {
            c_api::set_maximum(1);
        }
    }
    Some(was)
}

/// Even a failed last close drops its record, so a retry sees the page as it now stands.
fn leave(record: Option<u32>, page: usize, protect: u32) -> Option<()> {
    if let Some(i) = record
        && c_api::writers(i) > 1
    {
        c_api::remove_writer(i);
        c_api::left();
        return Some(());
    }
    let result = c_api::set(page, with_run(protect));
    if let Some(i) = record {
        c_api::swap_remove(i);
        c_api::closed();
    }
    result
}

/// Apply one page's policy and report its previous protection to the range loop.
pub fn change(page: usize, protect: u32, was: u32, caller: usize) -> Option<u32> {
    let record = find(page);
    if record.is_none() && was & RUN == 0 {
        c_api::set(page, protect)?;
        return Some(was);
    }
    if protect & RUN == 0 && protect & super::access_check::ACCESS != super::access_check::EXECUTE {
        raised(page, caller);
    }
    if protect & WRITE == 0 {
        leave(record, page, protect)?;
        Some(was)
    } else if let Some(i) = record {
        join(i, page, protect, was)
    } else {
        open(page, protect, was)
    }
}
