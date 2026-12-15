//! The raw join save's delete, off the SAVED record's path: a virus scanner can hold a large file's delete for a
//! minute, long enough for the relay to refuse the join. A thread of its own deletes it at the lowest priority; a
//! delete not finished when X4 closes leaves the file in mpjoin\, which the game's save list does not show.
use core::sync::atomic::Ordering::SeqCst;

use x4::crt::CBlock;
use x4::{os, thread};

use super::c_api;
use super::state::STATE;

/// C's join_raw_delete_later: a C-heap copy of `raw` (wide, with its 0) to a new thread that deletes the file; none
/// when the heap refuses; no thread: the copy freed (the count of deletes asked stays raised, as C's).
pub fn delete_later(raw: &[u16]) {
    let Some(copy) = CBlock::<u16>::allocate(raw.len()) else {
        return;
    };
    copy.with_mut(|room| room[..raw.len()].copy_from_slice(raw));
    STATE.raw_deletes.fetch_add(1, SeqCst);
    match crate::diagnostics::mem_count::start(0, c_api::raw_delete_entry, c_api::block_address(copy), 0) {
        Some(handle) => {
            handle.close();
        }
        None => copy.free(),
    }
}

/// C's join_raw_delete_main on the delete thread: the lowest priority, the delete (counted when it worked), the
/// copy freed.
pub fn delete_run(copy: CBlock<u16>) {
    thread::current().set_priority(thread::PRIORITY_LOWEST);
    if copy.with(os::delete_file) {
        STATE.raw_deletes_done.fetch_add(1, SeqCst);
    }
    copy.free();
}
