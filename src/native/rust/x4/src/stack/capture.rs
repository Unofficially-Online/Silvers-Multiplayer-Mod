//! Capture at the ABI entry so a walk of one frame reaches the exact caller, including in debug builds.
use core::ptr;
use core::sync::atomic::{Ordering, fence};

use crate::guard::FrameWalk;
use crate::{Ptr, os};

use super::runtime::{Runtime, increment, x4uw_unwind_frame_hash};
use super::walk::{DEPTH, walk};

/// The status reader samples the counter before it asks for the frequency.
#[unsafe(no_mangle)]
extern "C" fn unwind_counter() -> i64 {
    os::performance_counter()
}

/// The counter's rate in ticks per second.
#[unsafe(no_mangle)]
extern "C" fn unwind_frequency() -> i64 {
    os::performance_frequency()
}

/// Record the first counter sample once, publishing both values together.
fn start_clock(state: &Runtime, started: u64) {
    if state.clock_state.load(Ordering::Relaxed) == 0
        && state.clock_state.compare_exchange(0, 1, Ordering::SeqCst, Ordering::SeqCst).is_ok()
    {
        // SAFETY: we own the one initialization, writing the original C clock fields before publication.
        unsafe {
            os::QueryPerformanceCounter(state.first_counter);
            state.first_cycles.write(started);
        }
        fence(Ordering::SeqCst);
        state.clock_state.swap(2, Ordering::SeqCst);
    }
}

/// Compare both walks from the same context. For a short request the complete walk wins on disagreement.
fn compare(state: &Runtime, context: &mut FrameWalk, skip: u32, capacity: u32, frames: *mut Ptr) -> u16 {
    let mut again = context.clone();
    let mut full = [ptr::null_mut(); DEPTH as usize];
    let n = walk(state, context, skip, capacity, frames, true, false);
    let m = walk(state, &mut again, skip, capacity.min(DEPTH), full.as_mut_ptr(), false, true);
    increment(state.verified);
    if capacity > DEPTH {
        return n;
    }
    // SAFETY: both lengths fit the caller's buffer. A zero-length request can have a null output.
    let equal = n == m
        && (n == 0 || unsafe { core::slice::from_raw_parts(frames, n as usize) == &full[..m as usize] });
    if equal {
        return n;
    }
    increment(state.failures);
    state.mode.swap(0, Ordering::SeqCst);
    if m != 0 {
        // SAFETY: the private second walk holds m initialized pointers and cannot overlap the output.
        unsafe { ptr::copy_nonoverlapping(full.as_ptr(), frames, m as usize) };
    }
    m
}

/// Sample the caller before the clock and count. Mode two always compares, mode one every 256th capture.
#[unsafe(no_mangle)]
#[inline(never)]
extern "C" fn x4b5_capture(
    skip: u32,
    capacity: u32,
    frames: *mut Ptr,
    hash: *mut u32,
    state: &Runtime,
) -> u16 {
    let mut context = FrameWalk::here();
    let started = os::timestamp_counter();
    start_clock(state, started);
    let capacity = capacity.min(0xfffe);
    let count = increment(state.captures);
    let mode = state.mode.load(Ordering::Relaxed);
    let n = if mode != 0 && (mode == 2 || count & 255 == 0) {
        compare(state, &mut context, skip, capacity, frames)
    } else {
        walk(state, &mut context, skip, capacity, frames, mode != 0, false)
    };
    if !hash.is_null() {
        // SAFETY: the caller supplied the output word and the walk has filled the first n slots.
        unsafe { hash.write(x4uw_unwind_frame_hash(frames, n)) };
    }
    state.cycles.fetch_add(os::timestamp_counter().wrapping_sub(started) as i64, Ordering::SeqCst);
    n
}
