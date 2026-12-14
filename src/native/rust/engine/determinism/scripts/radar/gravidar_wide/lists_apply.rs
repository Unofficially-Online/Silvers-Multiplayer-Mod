//! Delay nonempty wide lists and flush them, in observed order, at the last occupied group.
use core::cell::Cell;
use core::ffi::CStr;

use x4::c::Opaque;
use x4::data::{gravidar, gravidar_zone_group};
use x4::{Address, CText, guard, os};

use super::c_api as c;
use super::entries_find::{Home, entries, record_of};
use super::state::{add, fail, table};
use super::types::{ENTRY, GROUP, PENDING};
use super::x4_needs::site;

/// Resolve the test override anew before every call, even within the same flush.
fn apply(worker: Opaque, list: Opaque) {
    let native = c::apply_override()
        .as_c_fn::<extern "C" fn(Opaque, Opaque)>()
        .unwrap_or_else(|| gravidar::proposed::function::APPLY_GROUP_LIST.as_c_fn());
    native(worker, list);
}

/// Clear the queue before calling X4, leaving the saved pointers available to the current flush.
fn discard() {
    c::pending.set(0);
    c::set_record(Address::NULL);
}

/// Count late lists first. A partial flush on unwind is a failure and does not count as a flush.
fn flush(worker: Opaque, index: u32) {
    let count = c::pending.get() as usize;
    discard();
    if count == 0 {
        return;
    }
    for i in 0..count {
        if table(&c::indices).at(i) < index {
            add(&c::late, 1);
        }
    }
    let done = Cell::new(false);
    guard::finally(
        || {
            for i in 0..count {
                apply(worker, c::list_at(i));
            }
            done.set(true);
        },
        || {
            if !done.get() {
                fail(CText::of(c"apply_exception"));
            }
        },
    );
    add(&c::flushes, 1);
}

/// Last occupied group, including the original behaviour of flushing after a failed lookahead.
fn is_last(group: Address, end: usize) -> bool {
    for at in (group.offset(GROUP).value()..end).step_by(GROUP) {
        let near = Address::new(at).offset(gravidar_zone_group::NEAR);
        let Some(lists) = near.read::<[usize; 6]>() else {
            fail(CText::of(c"groups"));
            break;
        };
        if lists[0] != lists[1] || lists[3] != lists[4] {
            return false;
        }
    }
    true
}

/// A rejected call never applies saved lists from a different scan.
fn checked(
    ret: Address,
    worker: Address,
    group: Address,
    list: Address,
) -> Result<(Home, u64), &'static CStr> {
    if ret != site().offset(5) {
        return Err(c"return");
    }
    let home = record_of(worker, group).filter(|h| !h.record.is_null()).ok_or(c"group")?;
    let [begin, end] = entries(list).ok_or(c"list")?;
    if c::pending.get() != 0 && (home.record != c::record() || home.index <= c::last.get()) {
        return Err(c"stale");
    }
    Ok((home, ((end - begin) / ENTRY) as u64))
}

/// Save a list's index and pointer before publishing its record and accounting the entries.
fn keep(home: &Home, list: Opaque, entries: u64) {
    let index = c::pending.get();
    table(&c::indices).set_at(index as usize, home.index);
    c::pending.set(index + 1);
    c::set_list_at(index as usize, list);
    c::set_record(home.record);
    c::last.set(home.index);
    add(&c::kept, 1);
    add(&c::entries, entries);
    if u64::from(c::pending.get()) > c::max.get() {
        c::max.set(u64::from(c::pending.get()));
    }
}

/// After deactivation only a strictly later group of the same record can finish the pending scan.
fn inactive(worker: Opaque, group: Address, list: Opaque) {
    if c::pending.get() != 0 {
        match record_of(Address::new(worker.value()), group) {
            Some(h) if h.record == c::record() && h.index > c::last.get() => flush(worker, h.index),
            _ => discard(),
        }
    }
    apply(worker, list);
}

/// Save and restore the calling thread's last error around every native operation.
pub fn run(ret: Address, worker: Opaque, list: Opaque) {
    let active = c::active_interlocked() != 0;
    let group = Address::new(list.value().wrapping_sub(gravidar_zone_group::WIDE));
    if !active {
        inactive(worker, group, list);
        return;
    }
    let mut error = os::last_error();
    add(&c::calls, 1);
    let (home, count) = match checked(ret, Address::new(worker.value()), group, Address::new(list.value())) {
        Ok(checked) => checked,
        Err(reason) => {
            fail(CText::of(reason));
            discard();
            os::set_last_error(error);
            apply(worker, list);
            return;
        }
    };
    if count != 0 {
        if c::pending.get() as usize == PENDING {
            fail(CText::of(c"overflow"));
            flush(worker, home.index);
            os::set_last_error(error);
            apply(worker, list);
            return;
        }
        keep(&home, list, count);
    } else {
        if c::pending.get() != 0 {
            c::last.set(home.index);
        }
        add(&c::direct, 1);
        os::set_last_error(error);
        apply(worker, list);
        error = os::last_error();
    }
    if is_last(group, home.groups[1]) && c::pending.get() != 0 {
        os::set_last_error(error);
        flush(worker, home.index);
        error = os::last_error();
    }
    os::set_last_error(error);
}
