//! The ring's frame counts: while a charge is between 0 and full, did the shown power move on since the frame
//! before, by the display clock and by the step clock (frame thread; the counters Interlocked).
use core::sync::atomic::Ordering;

use x4::AtomicI64;

use super::state::STATE;

/// The counter of a value against the one before: moved on, stood still or went back.
fn direction_of<'a>(
    value: f32,
    before: f32,
    moved: &'a AtomicI64,
    still: &'a AtomicI64,
    back: &'a AtomicI64,
) -> &'a AtomicI64 {
    if value > before {
        moved
    } else if value == before {
        still
    } else {
        back
    }
}

/// One drawn frame's ring: `shown` by the display clock, `stepped` by the step clock (C: scl_ring_count).
pub fn ring_count(shown: f32, stepped: f32) {
    let ring = &STATE.ring;
    if !(shown > 0.0 && shown < 1.0) {
        ring.last.set(-1.0);
        ring.step_last.set(-1.0);
        return;
    }
    ring.frames.fetch_add(1, Ordering::SeqCst);
    let last = ring.last.get();
    if last >= 0.0 {
        direction_of(shown, last, &ring.moved, &ring.still, &ring.back).fetch_add(1, Ordering::SeqCst);
    }
    let step_last = ring.step_last.get();
    if step_last >= 0.0 {
        direction_of(stepped, step_last, &ring.step_moved, &ring.step_still, &ring.step_back)
            .fetch_add(1, Ordering::SeqCst);
    }
    ring.last.set(shown);
    ring.step_last.set(stepped);
}
