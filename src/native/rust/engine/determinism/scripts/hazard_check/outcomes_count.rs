//! After each Move of a player object: what X4 did with the deadlines written before it, counted and folded
//! (C: hzc_after). Called by the player timer's Move wrapper on the UI thread, one call at a time.
use x4::Address;
use x4::data::player::{HAZARD_CHECK_DUE, HAZARD_CLICK_DUE, HAZARD_CLICK_INTERVAL};

use super::c_api;
use super::state::STATE;
use super::types::{INDEXES, WARNED_ABOVE};

/// The check deadline, the click deadline and the click interval, read in C's order (none after a failed one).
fn deadlines_read(player: Address) -> Option<(f64, f64, f64)> {
    Some((
        player.offset(HAZARD_CHECK_DUE).read::<f64>()?,
        player.offset(HAZARD_CLICK_DUE).read::<f64>()?,
        player.offset(HAZARD_CLICK_INTERVAL).read::<f64>()?,
    ))
}

/// Count the check (the check deadline changed), its warning and the click (the click deadline changed) of the
/// Move just run, per place; on an admitted tick fold them into the set.
pub fn count_after_move(player: Address, tick: u64, index: u32) {
    STATE.moving.set(Address::NULL);
    if !STATE.written.wrote.is_set() {
        return;
    }
    STATE.written.wrote.set(false);
    let counters = &STATE.counters;
    let Some((due, click, interval)) = deadlines_read(player) else {
        counters.unreadable.bump();
        return;
    };
    // C compares the bytes (memcmp): -0.0 and NaN payloads count as changes.
    let checked = due.to_bits() != STATE.written.due.get().to_bits();
    let clicked = click.to_bits() != STATE.written.click.get().to_bits();
    let warned = checked && interval > WARNED_ABOVE;
    let slot = if (index as usize) < INDEXES { index as usize } else { 0 };
    if STATE.written.due_tick.is_set() && tick != 0 && slot != 0 {
        STATE.by_index.tick.set_at(slot, tick);
    }
    if checked {
        counters.checks.bump();
        STATE.by_index.checks.bump_at(slot);
        counters.last_check.set(tick);
    }
    if warned {
        counters.warnings.bump();
    }
    if clicked {
        counters.clicks.bump();
        STATE.by_index.clicks.bump_at(slot);
    }
    if tick != 0 && (checked || clicked) {
        let event = tick
            ^ ((slot as u64) << 40)
            ^ (u64::from(checked) << 48)
            ^ (u64::from(warned) << 49)
            ^ (u64::from(clicked) << 50);
        counters.set.set(c_api::lockstep_mix(counters.set.get() ^ c_api::lockstep_mix(event)));
    }
}
