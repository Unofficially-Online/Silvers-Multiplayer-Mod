//! Which proposals a slot owns, which records apply and when its ship or viewpoint participates.
use super::c_api as c;
use super::types::{HANDOVER_LEAD, SLOTS};

/// Adaptive delay follows the capture tick. Without a provider the current delay applies to all rows.
pub fn delay_for(capture: u64) -> u32 {
    if c::has_delay_provider() != 0 { c::capture_delay(capture) } else { c::delay.get() }
}

/// Convert a one-based wire slot only after checking the table limit.
fn index(slot: u32) -> Option<usize> {
    (1..=SLOTS).contains(&slot).then(|| (slot - 1) as usize)
}

/// Return the absent slot's table position if the session names one.
pub fn absent_index(slot: u32) -> Option<usize> {
    index(slot).filter(|&i| c::absent.get() & (1 << i) != 0)
}

/// A named absence remains in the mask across handovers.
pub fn absent(slot: u32) -> bool {
    absent_index(slot).is_some()
}

/// The relay stops accepting a dropped slot's proposals at the recorded capture tick.
pub fn dropped(slot: u32, tick: u64) -> bool {
    index(slot).is_some_and(|i| c::dropped.get() & (1 << i) != 0 && tick >= c::drop_from(i))
}

/// A repeated drop mask never advances the first affected proposal.
pub fn note_drops(mask: u32, capture: u64) {
    for i in 0..SLOTS {
        let bit = 1 << i;
        if mask & bit != 0 && c::dropped.get() & bit == 0 {
            c::set_drop_from(i as usize, capture);
            c::dropped.set(c::dropped.get() | bit);
        }
    }
}

/// Membership is decided at proposal time, with drop taking precedence over handover.
pub fn present(slot: u32, tick: u64) -> bool {
    if dropped(slot, tick) {
        return false;
    }
    let Some(i) = absent_index(slot) else {
        return true;
    };
    c::first(i) != u64::MAX && tick >= c::first(i) && (c::until(i) == u64::MAX || tick < c::until(i))
}

/// A missing capture before the delay has elapsed silences only a named absent slot.
pub fn silent(slot: u32, tick: u64, delay: u32) -> bool {
    let capture = tick.checked_sub(u64::from(delay));
    if capture.is_some_and(|at| dropped(slot, at)) {
        return true;
    }
    absent(slot) && !capture.is_some_and(|at| present(slot, at))
}

/// An enrolled ship participates independently of whether its owner can still submit proposals.
pub fn enrolled(slot: u32, tick: u64) -> bool {
    absent_index(slot).is_none_or(|i| tick >= c::enrollment(i))
}

/// A view can precede the first proposal but closes as soon as an abort has been applied.
pub fn someone(slot: u32, tick: u64) -> bool {
    if c::view_present.get() == 0 || slot <= 1 || slot > SLOTS {
        return true;
    }
    if tick >= u64::from(c::delay.get()) && dropped(slot, tick - u64::from(c::delay.get())) {
        return false;
    }
    if c::view_present.get() < 2 {
        return true;
    }
    let Some(i) = absent_index(slot) else {
        return true;
    };
    c::first(i) != u64::MAX && c::until(i) == u64::MAX && tick.wrapping_add(HANDOVER_LEAD) >= c::first(i)
}
