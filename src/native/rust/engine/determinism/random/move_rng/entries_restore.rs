//! The stop: X4's entries back, the clock's first (C's mrng_unswap, bclk_restore, mrng_restore). An entry someone
//! else changed is left as it is.
use x4::Ordering;

use super::c_api;
use super::session_arm::{answer_wrapper, move_wrapper};
use super::sites::{ANSWER_SITES, MOVE_SITES, answer_entry, move_entry};
use super::state::STATE;

/// Give every Move entry we hold back; true when none is left.
pub fn moves_unswap() -> bool {
    let moves = &STATE.moves;
    let mut all = true;
    for (i, site) in MOVE_SITES.iter().enumerate() {
        if moves.swapped.get()[i] != 0 {
            if c_api::slot_swap(move_entry(site), move_wrapper(i).address(), site.target.entry()) {
                moves.swapped.set_at(i, 0);
            } else {
                all = false;
            }
        }
    }
    all
}

/// The clock off and its three entries back (each tried once; a foreign value stays).
fn clock_restore() {
    let clock = &STATE.clock;
    clock.rows_on.swap(0, Ordering::SeqCst);
    clock.clock_on.swap(0, Ordering::SeqCst);
    clock.observe_on.swap(0, Ordering::SeqCst);
    clock.load_mode.swap(0, Ordering::SeqCst);
    if clock.installed.get() == 0 {
        return;
    }
    for (i, site) in ANSWER_SITES.iter().enumerate() {
        let _ = c_api::slot_swap(answer_entry(site), answer_wrapper(i).address(), site.target.entry());
    }
    clock.installed.set(0);
}

/// The gate's stop (core/gate.c): the clock, then the Moves' entries back.
pub fn moves_restore() {
    let moves = &STATE.moves;
    clock_restore();
    moves.rows_on.swap(0, Ordering::SeqCst);
    moves.active.swap(0, Ordering::SeqCst);
    if moves.installed.get() == 0 {
        return;
    }
    if !moves_unswap() {
        // A foreign value stays.
        return;
    }
    moves.installed.set(0);
    moves.restored.set(1);
}
