//! Around the saver's join save (its thread, inside the gate's boundary) and around the joiner's load (main thread):
//! X4's writers' or readers' calls taken for the time, and the notes made ready.
use core::sync::atomic::Ordering::SeqCst;

use super::c_api::{
    Tables, calls_install, calls_restore, notes_allocate, notes_present, received_clear, received_set,
};
use super::state::STATE;

/// The side whose calls a save takes: X4's two <ref> writers.
const WRITERS: u32 = 0;
/// The side whose calls a load takes: X4's two <ref> readers.
const READERS: u32 = 1;
/// The package version that carries the SREF section.
const SREF_VERSION: u32 = 13;

/// Before the saver's join save: the buffer made once, the writers taken, the notes emptied; true when the save
/// notes (C's join_sref_save_begin).
pub fn arm_save() -> bool {
    STATE.saved.set(false);
    if !STATE.on.is_set() {
        return false;
    }
    if !notes_present() {
        notes_allocate();
    }
    if !notes_present() || !calls_install(WRITERS) {
        return false;
    }
    STATE.count.store(0, SeqCst);
    STATE.over.store(0, SeqCst);
    STATE.saver_thread.store(x4::os::thread_id(), SeqCst);
    true
}

/// After the saver's join save: the writers given back; its notes are the package's when the save ran and none was
/// lost (C's join_sref_save_end).
pub fn arm_save_end(saved: bool) {
    STATE.saver_thread.store(0, SeqCst);
    calls_restore();
    STATE.saved.set(saved && STATE.over.load(SeqCst) == 0);
}

/// Before the joiner's load: the counters zeroed; with a package of version 13 or later and notes, the readers
/// taken and the package's notes made the ones the reads take (C's join_sref_load_begin).
pub fn arm_load(tables: Tables) {
    STATE.read.set([0; 2]);
    STATE.set.set([0; 2]);
    STATE.apart.set(0);
    STATE.short.set(0);
    STATE.skipped.set(0);
    received_clear();
    STATE.received_count.set(0);
    STATE.received_at.set([0; 2]);
    if !STATE.on.is_set()
        || tables.version() < SREF_VERSION
        || tables.note_count() == 0
        || !calls_install(READERS)
    {
        return;
    }
    received_set(tables);
    STATE.received_count.set(tables.note_count());
    STATE.reading.store(1, SeqCst);
}

/// After the joiner's load: the readers given back, the package's notes no longer used (C's join_sref_load_end).
pub fn arm_load_end() {
    STATE.reading.store(0, SeqCst);
    calls_restore();
    received_clear();
    STATE.received_count.set(0);
}
