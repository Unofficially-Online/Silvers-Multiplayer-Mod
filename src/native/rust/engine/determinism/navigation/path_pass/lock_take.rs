//! The manager's read/write lock taken by hand as RunPass takes it: {LONG readers; CRITICAL_SECTION +8; HANDLE
//! event +0x30} (C: ppass_lock, ppass_read_leave, ppass_downgrade, ppass_upgrade, ppass_unlock).
use x4::Address;
use x4::sync::X4Lock;
use x4::thread::{Handle, WAIT_FOREVER};

use super::types::{LOCK_EVENT, LOCK_SECTION};

/// The lock's event (None: a null handle, on which C's calls fail and do nothing).
fn event_of(lock: Address) -> Option<Handle> {
    Handle::from_raw(lock.offset(LOCK_EVENT).load_plain::<*mut core::ffi::c_void>())
}

/// The lock's CRITICAL_SECTION.
fn section_of(lock: Address) -> X4Lock {
    X4Lock::at(lock.offset(LOCK_SECTION))
}

/// To the write lock, holding nothing: the section, the event reset, then the readers awaited.
pub fn lock(lock: Address) {
    section_of(lock).enter();
    if let Some(event) = event_of(lock) {
        event.reset();
    }
    if lock.load_plain::<i32>() != 0
        && let Some(event) = event_of(lock)
    {
        event.wait(WAIT_FOREVER);
    }
}

/// One reader leaves; the last one sets the event.
pub fn read_leave(lock: Address) {
    if lock.decrement_i32() == 0
        && let Some(event) = event_of(lock)
    {
        event.set();
    }
}

/// The write lock made a read lock: a reader more, the section left.
pub fn downgrade(lock: Address) {
    lock.increment_i32();
    section_of(lock).leave();
}

/// The read lock made the write lock again (RunPass leaves its read lock first, too).
pub fn upgrade(lock: Address) {
    read_leave(lock);
    self::lock(lock);
}

/// The write lock left.
pub fn unlock(lock: Address) {
    downgrade(lock);
    read_leave(lock);
}
