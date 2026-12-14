//! The records' lock: a CRITICAL_SECTION initialized by its first user (C's gsw_lock_on / gsw_lock_off).
use x4::Ordering;

use super::state::STATE;

/// Run `body` holding the records' lock (initialized first when no thread did yet; others wait for it).
pub fn locked<R>(body: impl FnOnce() -> R) -> R {
    if STATE.lock_ready.compare_exchange(0, 1, Ordering::SeqCst, Ordering::SeqCst).is_ok() {
        STATE.lock.init();
        STATE.lock_ready.swap(2, Ordering::SeqCst);
    }
    while STATE.lock_ready.compare_exchange(2, 2, Ordering::SeqCst, Ordering::SeqCst).is_err() {
        core::hint::spin_loop();
    }
    STATE.lock.plain(body)
}
