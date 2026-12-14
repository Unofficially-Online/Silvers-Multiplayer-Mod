//! Ownership of the entry, the gate tick's check, the restore at the stop and the gate's view of X4's bytes
//! under our jump (C: nrw_owned, nrw_check, nrw_restore, nrw_overlaps, nrw_unpatch_copy).
use x4::{CText, Ordering, image};

use super::c_api;
use super::entry_switch::switch;
use super::page_write::{entry, entry_state, page_ok};
use super::state::STATE;
use super::types::{Entry, HEAD};

/// Not installed, or the entry holds our jump and our page its code.
pub fn owned() -> bool {
    !STATE.hook.installed.is_set() || (entry_state() == Entry::OURS && page_ok())
}

/// Every gate tick: the watch's rows flushed; false (stop 198) once the entry or our page changed.
pub fn check() -> bool {
    c_api::watch_flush();
    let failures = &STATE.watch.failures;
    if failures.load(Ordering::SeqCst) != 0 {
        return false;
    }
    if !owned() {
        STATE.hook.stage.set(CText::of(c"site_changed"));
        failures.fetch_add(1, Ordering::SeqCst);
        return false;
    }
    true
}

/// At the stop: the hold, the store owner and the store counts end, then X4's bytes back while the entry
/// holds our jump.
pub fn restore() {
    STATE.hold.on.swap(0, Ordering::SeqCst); // every call runs as X4's own from here
    STATE.stores.owner_on.swap(0, Ordering::SeqCst);
    STATE.stores.counting.swap(0, Ordering::SeqCst);
    let hook = &STATE.hook;
    if !hook.installed.is_set() {
        return;
    }
    if entry_state() != Entry::OURS {
        hook.stage.set(CText::of(c"restore_foreign"));
        return;
    }
    if !switch(false) {
        hook.stage.set(CText::of(c"restore_busy"));
        return;
    }
    hook.installed.set(false);
    hook.restored.set(true);
    STATE.watch.watching.swap(0, Ordering::SeqCst);
    hook.stage.set(CText::of(c"restored"));
    let hold_stage = STATE.hold.stage.get().bytes();
    if hold_stage.is_some_and(|stage| stage.first() == Some(&b'a')) {
        STATE.hold.stage.set(CText::of(c"restored"));
    }
    c_api::watch_flush();
}

/// `bytes` bytes at `source` cover part of our jump while it may be in place.
pub fn overlaps(source: usize, bytes: usize) -> bool {
    if STATE.hook.any.load(Ordering::SeqCst) == 0 || image::base().is_null() || source == 0 || bytes == 0 {
        return false;
    }
    let at = entry().value();
    source < at + HEAD && source.wrapping_add(bytes) > at
}

/// In the `bytes` bytes of `copy` (read from `source`), the entry's bytes it covers read as X4's own;
/// `copy` is not touched when they are not covered.
pub fn unpatch_copy<'a>(source: usize, bytes: usize, copy: impl FnOnce() -> &'a mut [u8]) {
    if !overlaps(source, bytes) {
        return;
    }
    let at = entry().value();
    let original = c_api::original();
    let copy = copy();
    for (i, &byte) in original.iter().enumerate() {
        if at + i >= source && at + i < source.wrapping_add(bytes) {
            copy[at + i - source] = byte;
        }
    }
}
