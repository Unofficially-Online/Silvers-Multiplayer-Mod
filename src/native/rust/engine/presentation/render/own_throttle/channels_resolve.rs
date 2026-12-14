//! Boost and travel as the HUD shows them: the simulation's level, unless an own intent of the window (the grace
//! before T plus the input delay after it) stands; an applied intent the simulation never showed is refused.
use x4::data::input_mapping as ids;

use super::c_api;
use super::levels_latch;
use super::records_read::record;
use super::state::STATE;
use super::types::{BOOST, KIND_ACTION, KIND_STATE, REFUSE_HOLD_TICKS, Record};

/// The intent a record carries for channel `ch`, folded in order from `before`: whether it carries one, and the
/// level after it (othr_intent).
pub fn intent(ch: usize, r: &Record, toggle: bool, before: u8) -> (bool, u8) {
    let mut any = false;
    let mut level = before;
    for e in r.events() {
        let id = u32::from(e.id);
        if ch == BOOST {
            if e.kind == KIND_STATE && id == ids::proposed::STATE_BOOST {
                let on = e.value != 0;
                if toggle {
                    if on {
                        level = u8::from(level == 0);
                        any = true;
                    }
                } else {
                    level = u8::from(on);
                    any = true;
                }
            } else if e.kind == KIND_ACTION && id == ids::proposed::ACTION_STOP {
                level = 0;
                any = true;
            }
        } else if e.kind == KIND_ACTION && id == ids::proposed::ACTION_TOGGLE_TRAVEL_MODE {
            level = u8::from(level == 0);
            any = true;
        }
    }
    (any, level)
}

/// The shown level of channel `ch` at `t` (the HUD's call) and whether an intent stands; the simulation's `sim`
/// when none does (othr_channel).
pub fn channel(ch: usize, slot: u32, t: u64, sim: u8, toggle: bool) -> (u8, bool) {
    let refused_at = STATE.model.refused_at.at(ch);
    if refused_at != 0
        && (sim != STATE.model.refused_state.at(ch) || t > refused_at.wrapping_add(REFUSE_HOLD_TICKS))
    {
        STATE.model.refused_at.set_at(ch, 0);
    }
    let grace = u64::from(STATE.model.grace_ticks.get());
    let first = if t > grace { t - grace + 1 } else { 1 };
    let mut shown = sim;
    let mut prev = sim;
    let mut open = false;
    let mut primed = false;
    let last = t.wrapping_add(u64::from(c_api::pilot_delay()));
    let mut u = first;
    while u <= last {
        let tick = u;
        u = u.wrapping_add(1);
        let mut r = Record::ZEROED;
        if !record(slot, tick, t, &mut r) {
            continue;
        }
        let (any, mut after) = intent(ch, &r, toggle, prev);
        if !any {
            continue;
        }
        if !primed {
            // the level before the window's first intent: the simulation's then (or now, for a pending one)
            let mut then = sim;
            if tick <= t
                && tick > 1
                && let Some(level) = levels_latch::at(ch, tick - 1)
            {
                then = level;
            }
            prev = then;
            primed = true;
            after = intent(ch, &r, toggle, prev).1;
        }
        if after == prev {
            continue;
        }
        if after != 0 && STATE.model.refused_at.at(ch) != 0 {
            continue; // after a refusal no switch-on of its own
        }
        if tick <= t {
            // Applied: confirmed once the simulation showed it at a tick since, refused after the grace without.
            let mut seen = false;
            let mut asked = 0u32;
            let mut v = tick;
            while v <= t {
                let l = levels_latch::entry(ch, v);
                if l.valid != 0 && l.tick == v {
                    asked += 1;
                    if l.state == after {
                        seen = true;
                        break;
                    }
                }
                v += 1;
            }
            if seen {
                prev = after;
                open = false;
                shown = sim;
                continue;
            }
            if t - tick + 1 >= grace {
                if STATE.model.refused_at.at(ch) == t {
                    continue; // the HUD asked twice this tick
                }
                if u64::from(asked) * 2 >= grace {
                    STATE.counts.refused.bump_at(ch);
                    STATE.model.refused_at.set_at(ch, t);
                    STATE.model.refused_state.set_at(ch, sim);
                } else {
                    STATE.counts.unseen.bump_at(ch);
                }
                continue; // the level stays what it was
            }
        }
        prev = after;
        shown = after;
        open = true;
    }
    (if open { shown } else { sim }, open)
}
