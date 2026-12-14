//! Where the main thread is: each mark starts a stretch; a relay wait is none (marks.h).
use x4::{Ordering, os};

use super::state::STATE;
use super::types::{WHERE_GATE, WHERE_NAMES, WHERE_PASS};

/// The main thread is now at `at`: a new stretch begins (swatch_mark).
pub fn mark(at: i32, loading: u8) {
    let now = os::performance_counter();
    STATE.marks.at.swap(at, Ordering::SeqCst);
    STATE.marks.loading.swap(i32::from(loading), Ordering::SeqCst);
    STATE.marks.since.swap(now, Ordering::SeqCst);
}

/// Around a blocking receive of the relay's: the main thread's waits for permits never count (swatch_wait).
pub fn wait() {
    STATE.marks.since.swap(0, Ordering::SeqCst);
}

/// The wait is over: the gate's own code has the main thread again (swatch_waited).
pub fn waited() {
    // C: (unsigned char)InterlockedCompareExchange(&swatch_loading, 0, 0)
    let loading = STATE.marks.loading.load(Ordering::SeqCst) as u8;
    mark(WHERE_GATE, loading);
}

/// A mark's name; "?" for a value that is none (swatch_name).
pub fn name(at: i32) -> &'static str {
    if (0..=WHERE_PASS).contains(&at) { WHERE_NAMES[at as usize] } else { "?" }
}

/// Checks the pass wait label and the fallback for an unknown wait.
#[test]
fn pass_wait_has_its_own_name() {
    assert_eq!(name(WHERE_PASS), "pass");
    assert_eq!(name(WHERE_PASS + 1), "?");
}
