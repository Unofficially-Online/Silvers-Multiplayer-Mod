//! This thread's context: a slot taken at its first fill and kept, so the loop takes no lock (C's fsc_mine).
use core::sync::atomic::Ordering::{Relaxed, SeqCst};

use super::state::STATE;

/// The index of this thread's context; None when more threads fill than there are contexts (C's fsc_mine).
pub fn context_mine() -> Option<usize> {
    let thread = x4::os::thread_id() as i32;
    for (i, context) in STATE.contexts.iter().enumerate() {
        if context.owner.load(Relaxed) == thread {
            return Some(i);
        }
    }
    for (i, context) in STATE.contexts.iter().enumerate() {
        if context.owner.load(Relaxed) == 0
            && context.owner.compare_exchange(0, thread, SeqCst, SeqCst).is_ok()
        {
            return Some(i);
        }
    }
    None
}
