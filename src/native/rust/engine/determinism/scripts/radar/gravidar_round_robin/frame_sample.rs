//! Admit a known starting phase and then check one cursor advance per pending pass.
use x4::gate;

use super::c_api as c;
use super::cursor_read::{advance, sample};
use super::state::{add, hash_word, stage};
use super::types::{HOLD, Mode, Unavailable};
use super::worker_bind::bind;

/// The held worker must still be at zero, otherwise exactly one pass must have run from zero.
pub fn admit() -> bool {
    if c::armed() == 0 {
        return true;
    }
    if !bind() {
        return false;
    }
    let now = match sample(Mode::Read) {
        Ok(now) => now,
        Err(Unavailable::Busy) => return stage(c"admit_busy", false),
        Err(Unavailable::Unreadable) => return stage(c"admit_read", false),
    };
    c::boot_cursor.set(now.cursor);
    c::boot_count.set(now.count);
    if c::zeroed.get() == 0 {
        return stage(c"admit_unzeroed", false);
    }
    let expected = if c::schedule_mask.get() & HOLD != 0 { 0 } else { advance(0, now.count) };
    if now.cursor != expected {
        return stage(c"admit_phase", false);
    }
    c::latched.set(i32::from(now.cursor != 0));
    c::schedule_cursor.set(now.cursor);
    c::schedule_count.set(now.count);
    c::pending.set(0);
    c::hash.set(hash_word(hash_word(c::hash.get(), now.cursor), now.count));
    c::admitted.set(1);
    stage(c"admitted", true)
}

/// Publish the sample before the turn callback chooses the divisor for the next pass.
pub fn frame() -> bool {
    if c::armed() == 0 {
        return true;
    }
    if c::admitted.get() == 0 || c::slot().is_null() {
        return stage(c"frame_unadmitted", false);
    }
    if c::permuted.get() != 0 {
        return stage(c"order_unrestored", false);
    }
    if !bind() {
        return false;
    }
    let now = match sample(Mode::Read) {
        Ok(now) => now,
        Err(Unavailable::Busy) => return stage(c"frame_busy", false),
        Err(Unavailable::Unreadable) => return stage(c"frame_read", false),
    };
    if now.enabled != 1 {
        return stage(c"disabled", false);
    }
    let expected = if c::pending.get() != 0 {
        advance(c::schedule_cursor.get(), now.count)
    } else {
        c::schedule_cursor.get()
    };
    if now.cursor != expected {
        add(&c::irregular, 1);
        return stage(c"irregular", false);
    }
    let hash = hash_word(hash_word(c::hash.get(), gate::tick()), now.cursor);
    c::hash.set(hash_word(hash_word(hash, now.count), c::order_hash.get()));
    c::schedule_cursor.set(now.cursor);
    c::schedule_count.set(now.count);
    c::pending.set(1);
    c::sample_tick.set(gate::tick());
    add(&c::samples, 1);
    if c::turn_ok() == 0 {
        return stage(c"turn", false);
    }
    stage(c"frame", true)
}
