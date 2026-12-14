//! Publish under the ready lock, then sort marked sectors while holding the worker's list lock.
use core::cell::Cell;

use x4::c::Opaque;
use x4::data::gravidar;
use x4::guard::{self, Flow};
use x4::sync::X4Lock;
use x4::{Address, CText, os};

use super::c_api as c;
use super::entries_find::records;
use super::groups_move::sort_record;
use super::plans_cache;
use super::state::{MARKS, add, fail, refuse};
use super::types::{RECORD, SECTORS, SORT};

/// A failed sort may have moved earlier records. Keep them available to settle.
fn sort_locked(worker: Address) -> bool {
    c::perm_used.set(0);
    c::sorted_count.set(0);
    c::permuted.set(1);
    c::unnamed_now.set(0);
    let Some([begin, end]) = records(worker) else {
        return refuse(c"sort_read");
    };
    let plans = plans_cache::usable();
    let count = (end - begin) / RECORD;
    let some = c::has_marks() != 0
        && count <= SECTORS
        && c::scan_marks(worker, count as u32, MARKS.as_ptr().cast()) != 0;
    for (index, at) in (begin..end).step_by(RECORD).enumerate() {
        if (!some || MARKS.at(index) != 0) && !sort_record(Address::new(at), index, plans) {
            return false;
        }
    }
    add(&c::sorts, 1);
    true
}

/// Count the list lock's wait and release in the elapsed time even on an ordinary refusal.
fn sort(worker: Address) -> bool {
    let start = os::performance_counter() as u64;
    let ok = X4Lock::at(worker.offset(gravidar::SECTOR_LIST_LOCK)).plain(|| sort_locked(worker));
    c::step_qpc.set((os::performance_counter() as u64).wrapping_sub(start));
    add(&c::sort_qpc, c::step_qpc.get());
    ok
}

/// Resolve the inner publish once, before deciding whether the call needs the ready lock.
pub fn publish(worker: Opaque, reset: u8) {
    let inner = c::inner()
        .as_c_fn::<extern "C" fn(Opaque, u8)>()
        .unwrap_or_else(|| gravidar::function::PUBLISH_RESULTS.as_c_fn());
    if c::mode.get() != SORT || c::active_interlocked() == 0 || c::permuted.get() != 0 || reset != 0 {
        if c::permuted.get() != 0 {
            fail(CText::of(c"sort_unsettled"));
        }
        inner(worker, reset);
        return;
    }
    let at = Address::new(worker.value());
    let ready = X4Lock::at(at.offset(gravidar::READY_LOCK));
    let ok = Cell::new(false);
    ready.enter();
    guard::finally_flow(
        || {
            inner(worker, reset);
            ok.set(sort(at));
            Flow::Done(())
        },
        |abnormal| {
            ready.leave();
            if !ok.get() {
                fail(if abnormal { CText::of(c"sort_exception") } else { c::stage() });
            }
        },
    );
}
