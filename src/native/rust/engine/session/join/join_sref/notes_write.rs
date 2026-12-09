//! The saver: one value a <ref> writer is given, noted in the writers' order (the hook, the saver's thread).
use core::sync::atomic::Ordering::SeqCst;

use x4::Address;

use super::c_api::{note_store, notes_present};
use super::state::STATE;
use super::types::{NOTES_CAPACITY, SrefRecord, value_bytes};

/// Notes `value` of `kind` when this is the saver's thread during its join save (C's join_sref_note).
pub fn write_note(kind: u32, value: Address) {
    let saver = STATE.saver_thread.load(SeqCst);
    if saver == 0 || saver != x4::os::thread_id() || !notes_present() {
        return;
    }
    // InterlockedIncrement(&n) - 1: the place before the increment
    let at = STATE.count.fetch_add(1, SeqCst);
    let Ok(place) = u32::try_from(at) else {
        STATE.over.store(1, SeqCst);
        return;
    };
    if place >= NOTES_CAPACITY {
        STATE.over.store(1, SeqCst);
        return;
    }
    let mut record = SrefRecord::ZERO;
    record.kind = kind;
    let read = !value.is_null() && value.read_into(&mut record.value[..value_bytes(kind)]);
    note_store(place as usize, &record);
    if !read {
        // a hole would shift every later note
        STATE.over.store(1, SeqCst);
    }
}
