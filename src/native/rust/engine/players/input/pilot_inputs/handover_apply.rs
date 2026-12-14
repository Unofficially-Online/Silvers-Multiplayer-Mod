//! Absence configuration, the first proposal after a handover and the cutoff after an abort.
use super::c_api as c;
use super::presence_resolve::absent_index;
use super::types::{HANDOVER_LEAD, SLOTS, TICK_MAX};

/// An exact repeat is allowed even after the first step, as on a UI reload.
pub fn arm(mask: u32, rejoin: u32) -> bool {
    if c::absent.get() != 0 {
        return mask == c::absent.get() && rejoin == c::rejoin_mask.get();
    }
    if mask == 0 || mask & 1 != 0 || mask >= 1 << SLOTS || rejoin & !mask != 0 || c::issued() != 0 {
        return false;
    }
    for i in 0..SLOTS as usize {
        let first = if rejoin & (1 << i) != 0 { 0 } else { u64::MAX };
        c::set_until(i, u64::MAX);
        c::set_enrollment(i, first);
        c::set_first(i, first);
    }
    c::clear_skips();
    c::absent.set(mask);
    c::rejoin_mask.set(rejoin);
    true
}

/// Schedule the first own proposal, retaining an earlier ship enrollment across a rejoin.
pub fn handover(slot: u32, first: u64, now: u64) -> bool {
    let Some(i) = absent_index(slot) else {
        return false;
    };
    if first < now.wrapping_add(HANDOVER_LEAD) || first > TICK_MAX {
        return false;
    }
    if c::first(i) != u64::MAX && c::until(i) == u64::MAX {
        return false;
    }
    c::set_first(i, first);
    c::set_until(i, u64::MAX);
    if c::enrollment(i) == u64::MAX {
        c::set_enrollment(i, first);
    }
    true
}

/// Close the interval at the relay's stand-in proposal. Cancel enrollment only before the build at H-2.
pub fn abort(slot: u32, now: u64, lookahead: u32) -> bool {
    let Some(i) = absent_index(slot) else {
        return false;
    };
    if c::first(i) == u64::MAX || c::until(i) != u64::MAX {
        return true;
    }
    // The guard adds one as an unsigned 32-bit value. The subtraction uses the tick's width.
    let cutoff = if now >= u64::from(lookahead.wrapping_add(1)) {
        now.wrapping_sub(1).wrapping_sub(u64::from(lookahead))
    } else {
        0
    };
    c::set_until(i, cutoff);
    if c::enrollment(i) == c::first(i) && now.wrapping_add(2) < c::enrollment(i) {
        c::set_enrollment(i, u64::MAX);
    }
    true
}

/// Validate all seven triples and the final terminator before changing any session state.
pub fn restore(mut saved: c::Saved) -> bool {
    let Some(mask) = saved.mask() else {
        return false;
    };
    if mask != c::absent.get() || c::absent.get() == 0 {
        return false;
    }
    let mut slots = [[0; 3]; SLOTS as usize];
    for (i, triple) in slots.iter_mut().enumerate().skip(1) {
        let Some(values) = saved.triple() else {
            return false;
        };
        if values.iter().any(|&value| value < -1) {
            return false;
        }
        *triple = values.map(|value| value as u64);
        if c::absent.get() & (1 << i) == 0 && values.iter().any(|&value| value >= 0) {
            return false;
        }
    }
    if !saved.at_end() {
        return false;
    }
    for (i, [first, until, enrollment]) in slots.into_iter().enumerate().skip(1) {
        c::set_first(i, first);
        c::set_until(i, until);
        c::set_enrollment(i, enrollment);
    }
    true
}
