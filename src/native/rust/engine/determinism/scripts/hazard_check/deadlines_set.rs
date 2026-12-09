//! Before each Move of a player object: the check's and the click's deadlines put on the tick grid (C: hzc_hz,
//! hzc_due, hzc_before). Called by the player timer's Move wrapper on the UI thread, one call at a time.
use x4::Address;
use x4::data::player::{HAZARD_CHECK_DUE, HAZARD_CLICK_DUE, REGION_MUSIC_HOLD};
use x4::data::timer::proposed::function::GET_REAL_TIME;
use x4::math::{fabs, isfinite};

use super::c_api;
use super::state::STATE;
use super::types::{CHECK_NOW, DEFAULT_TICK_HZ, HOLD_TIE, INDEXES};

/// The gate's tick rate (30 when none is set).
pub fn tick_hz() -> u32 {
    let hz = c_api::gate_tick_hz();
    if hz != 0 { hz } else { DEFAULT_TICK_HZ }
}

/// A check tick for this object: once a game second, once per object (index 0: no place, no once-rule).
fn is_check_tick(tick: u64, index: u32) -> bool {
    if tick == 0 || !tick.is_multiple_of(u64::from(tick_hz())) {
        return false;
    }
    index as usize >= INDEXES || index == 0 || STATE.by_index.tick.at(index as usize) != tick
}

/// X4's real time, or a test's clock.
fn real_time() -> f64 {
    let clock =
        STATE.clock_override.get().unwrap_or_else(|| GET_REAL_TIME.as_c_fn::<extern "C" fn() -> f64>());
    clock()
}

/// Set the player's check and click deadlines to "check now" on a check tick, else to real time + 1.0; a music
/// hold within the tie of real time moves onto it on a check tick.
pub fn set_before_move(player: Address, tick: u64, index: u32) {
    let counters = &STATE.counters;
    counters.calls.bump();
    STATE.written.wrote.set(false);
    STATE.moving.set(player);
    let mut hold = 0.0;
    let readable = !player.is_null()
        && player.offset(HAZARD_CHECK_DUE).read::<f64>().is_some()
        && player.offset(HAZARD_CLICK_DUE).read::<f64>().is_some()
        && match player.offset(REGION_MUSIC_HOLD).read::<f64>() {
            Some(value) => {
                hold = value;
                true
            }
            None => false,
        };
    if !readable {
        counters.unreadable.bump();
        return;
    }
    let real = real_time();
    if !isfinite(real) {
        counters.unreadable.bump();
        return;
    }
    let now = is_check_tick(tick, index);
    if tick != 0 {
        counters.admitted.bump();
    } else {
        counters.blocked.bump();
    }
    let deadline = if now { CHECK_NOW } else { real + 1.0 };
    STATE.written.click.set(deadline);
    STATE.written.due.set(deadline);
    if now && isfinite(hold) && fabs(real - hold) <= HOLD_TIE && hold != real {
        player.offset(REGION_MUSIC_HOLD).store_plain::<f64>(real);
        counters.held.bump();
    }
    player.offset(HAZARD_CHECK_DUE).store_plain::<f64>(STATE.written.due.get());
    player.offset(HAZARD_CLICK_DUE).store_plain::<f64>(STATE.written.click.get());
    STATE.written.wrote.set(true);
    STATE.written.due_tick.set(now);
}
