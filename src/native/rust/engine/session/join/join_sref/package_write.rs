//! The saver: its notes into the package's tables (after the join save, before the package is built).
use core::sync::atomic::Ordering::SeqCst;

use super::c_api::Tables;
use super::state::STATE;
use super::types::NOTES_CAPACITY;

/// Copies the last join save's notes into `tables` when that save noted all of them (C's join_capture_sref).
pub fn write_package(tables: Tables) {
    if !STATE.saved.is_set() {
        return;
    }
    STATE.saved.set(false);
    let count = STATE.count.load(SeqCst);
    let Ok(count) = u32::try_from(count) else {
        return;
    };
    if count == 0 || count > NOTES_CAPACITY || STATE.over.load(SeqCst) != 0 {
        return;
    }
    let _ = tables.store_notes(count);
}
