//! Take two independent samples before publishing a canonical frame to the wire.
use x4::os;

use super::c_api::{self as c, Buffer};
use super::types::{Boundary, CAPACITY, Frame, Hold, empty_frame};
use super::{actor_read, hold_read, x4_needs};

/// A frame must be joined and command-free at the requested tick.
fn joined(tick: u64) -> bool {
    os::thread_id() == c::main_thread()
        && c::boot_phase() == 3
        && c::active() != 0
        && c::pair() != 0
        && c::identity_failures() == 0
        && c::calls() == tick as i64
        && c::returns() == tick as i64
        && c::proposal_empty() != 0
        && c::input_empty(0) != 0
        && c::input_empty(1) != 0
}

/// Expose the partially populated frame on failure and the initial hold only on success.
pub fn sample(frame: &mut Frame, tick: u64, at: Boundary) -> Option<Hold> {
    c::clear_frame(frame);
    c::stage(c"joined_boundary");
    if !joined(tick) {
        return None;
    }
    let find = x4_needs::registry()?;
    let before = hold_read::sample(at)?;
    c::copy_contract(&mut frame.contract);
    frame.receipt_tick = tick;
    frame.returns = tick;
    frame.calls = tick;
    frame.tick = tick;
    frame.game = before.game;
    for (i, actor) in frame.actors.iter_mut().enumerate() {
        actor_read::read(i, find, &before.banks, actor)?;
    }
    c::stage(c"local_hold_recheck");
    (hold_read::sample(at)? == before).then_some(before)
}

/// Encode straight into the caller's bytes before beginning the second independent sample.
pub fn two_pass(tick: u64, out: Buffer, hold: &mut Hold, at: Boundary) -> Option<usize> {
    let mut first = empty_frame();
    let mut second = empty_frame();
    let mut verify = [0; CAPACITY];
    let initial = sample(&mut first, tick, at)?;
    c::stage(c"encode");
    let length = out.encode(&first);
    if length == 0 {
        return None;
    }
    let check = sample(&mut second, tick, at)?;
    c::stage(c"same_boundary_recheck");
    if initial != check
        || Buffer::new(&mut verify).encode(&second) != length
        || !out.matches(&verify[..length])
        || !hold_read::current(&initial, at)
    {
        return None;
    }
    *hold = initial;
    complete();
    Some(length)
}

/// Reset the diagnostic only after a complete frame.
fn complete() {
    c::failure_id.set(0);
    c::stage(c"complete");
}

/// The count publishes the bytes, guard and length together to readers.
pub fn capture(tick: u64, at: Boundary) -> bool {
    if c::configured.get() == 0 || tick > u64::from(c::limit.get()) {
        return true;
    }
    if c::failures() != 0 || tick != c::count() as u64 {
        return false;
    }
    let mut held = Hold::default();
    let index = tick as usize;
    let Some(length) = two_pass(tick, Buffer::published(index), &mut held, at) else {
        c::count_failure();
        return false;
    };
    c::publish_hold(index, &held);
    c::publish_length(index, length as u32);
    complete();
    c::count_frame();
    true
}
