//! region_reader (C's rc_fs_read, rc_fs_reader_yield): the whole region pass registers ONCE as a reader of
//! the component view caches (path_parallel's readers' count), not once per cell and region. Writers keep
//! their turn: before every cell's generation and between the stores the pass gives the registration up while
//! a writer holds the readers' lock, and takes it again (counted: the yields, and gave_way for quiet_cells,
//! whose reads of the published caches are then read again). The lock's owner is peeked without the lock (a
//! racy read, as C's).
use x4::Ordering;

use super::super::c_api::{readers_enter, readers_leave, readers_lock_owned};
use super::super::state::STATE;

/// Register (`enter` non-zero) or give the registration up (C's rc_fs_read); the tests' hook in place of the
/// readers' count when set. The held flag keeps `enter` as C stores it.
pub fn read(enter: i32) {
    STATE.fs_reader_held.set(enter);
    if let Some(test) = STATE.fs_reader_test.get() {
        test(enter);
        return;
    }
    if enter != 0 {
        readers_enter();
    } else {
        readers_leave();
    }
}

/// Give the registration up and take it again while a writer holds the readers' lock (C's
/// rc_fs_reader_yield); nothing while none is held. The tests' writer hook answers when set.
pub fn reader_yield() {
    if STATE.fs_reader_held.get() == 0 {
        return;
    }
    let writer = match STATE.fs_writer_test.get() {
        Some(test) => test() != 0,
        None => readers_lock_owned() != 0,
    };
    if !writer {
        return;
    }
    read(0);
    read(1);
    STATE.fs_reader_yields.fetch_add(1, Ordering::SeqCst);
    STATE.fs_gave_way.fetch_add(1, Ordering::SeqCst);
}
