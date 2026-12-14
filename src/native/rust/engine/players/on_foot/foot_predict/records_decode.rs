//! The walking bank, as X4's handlers write it (C's foot_predict/bank.h): stock records folded into it, and what
//! each update takes from it.
use x4::data::input::proposed::{
    ACTION_FP_RUN, CONTEXT_FIRST_PERSON, RANGE_FP_STRAFE, RANGE_FP_YAW, RANGE_MOUSELOOK_PITCH,
    RANGE_MOUSELOOK_YAW, STATE_FP_JUMP, STATE_FP_MOVE_FORWARD, STATE_FP_RUN_FORWARD,
};
use x4::math::fabs;

use super::c_api::{self, STOCK_ACTION, STOCK_RANGE, STOCK_SPACE, STOCK_STATE};
use super::state::STATE;
use super::types::{Bank, EVENTS_MAX, HIST, Input, Record, Slot, TAP_S, key};

/// The bank's key of an input state id, None for any other state.
pub fn key_index(id: u32) -> Option<usize> {
    if (STATE_FP_MOVE_FORWARD..=STATE_FP_JUMP).contains(&id) {
        Some((id - STATE_FP_MOVE_FORWARD) as usize)
    } else if id == STATE_FP_RUN_FORWARD {
        Some(key::RUN_FORWARD)
    } else {
        None
    }
}

/// A stick axis with its dead zone, clamped to -1..1.
pub fn dead(x: f32) -> f64 {
    let v = x as f64;
    if fabs(v) < 0.05 {
        0.0
    } else if v > 1.0 {
        1.0
    } else if v < -1.0 {
        -1.0
    } else {
        v
    }
}

/// One record (None: none) into the bank as X4's handlers write it, then what the update at tick t takes from it.
pub fn fold(b: &mut Bank, r: Option<&Record>, t: u64, input: &mut Input) {
    b.mouse[0] = 0.0;
    b.mouse[1] = 0.0;
    if let Some(r) = r {
        let mut i = 0u32;
        while i < r.count && (i as usize) < EVENTS_MAX {
            fold_event(b, &r.events[i as usize], t);
            i += 1;
        }
    }
    let k = b.key;
    let fk = k[key::FORWARD] != 0 || k[key::RUN_FORWARD] != 0;
    let bk = k[key::BACK] != 0;
    let sl = k[key::STRAFE_LEFT];
    let sr = k[key::STRAFE_RIGHT];
    *input = Input::ZERO;
    if fk || bk {
        input.fwd = if fk && !bk {
            1.0
        } else if bk && !fk {
            -1.0
        } else {
            0.0
        };
    } else {
        input.fwd = -dead(b.axis[2]);
        if input.fwd != 0.0 {
            input.analog |= 1; // FP_WALK stores -value
        }
    }
    if sl != 0 || sr != 0 {
        input.strafe = sr as f64 - sl as f64;
    } else {
        input.strafe = dead(b.axis[3]);
        if input.strafe != 0.0 {
            input.analog |= 2;
        }
    }
    if k[key::TURN_LEFT] != 0 || k[key::TURN_RIGHT] != 0 {
        input.turn = k[key::TURN_RIGHT] as f64 - k[key::TURN_LEFT] as f64;
    } else {
        input.turn = dead(b.axis[0]);
    }
    if k[key::LOOK_UP] != 0 || k[key::LOOK_DOWN] != 0 {
        input.look = k[key::LOOK_UP] as f64 - k[key::LOOK_DOWN] as f64;
    } else {
        input.look = -dead(b.axis[1]);
    }
    if !(input.fwd > 1e-6) {
        b.run = 0; // no run unless forward
    }
    input.run = b.run;
    input.slow = k[key::SLOW];
    input.crouch = k[key::CROUCH];
    input.mouse[0] = b.mouse[0] as f64;
    input.mouse[1] = b.mouse[1] as f64;
}

/// One event of a record into the bank.
fn fold_event(b: &mut Bank, e: &super::types::Event, t: u64) {
    let id = e.id as u32;
    if e.kind == STOCK_SPACE && id == CONTEXT_FIRST_PERSON {
        *b = Bank::ZERO; // the first-person edge resets the bank
        return;
    }
    if e.kind == STOCK_ACTION && id == ACTION_FP_RUN {
        b.run = (b.run == 0) as u8;
        return;
    }
    if e.kind == STOCK_STATE {
        let Some(k) = key_index(id) else { return };
        let on = (e.value != 0) as u8;
        if on != 0 && k == key::FORWARD {
            // the double tap
            if b.tapped != 0 && t >= b.tap && (t - b.tap) as f64 * c_api::tick_dt() < TAP_S - 1e-9 {
                b.run = 1;
            }
            b.tap = t;
            b.tapped = 1;
        }
        if on != 0 && k == key::RUN_FORWARD {
            b.run = 1;
        }
        b.key[k] = on;
        return;
    }
    if e.kind == STOCK_RANGE {
        let f = f32::from_bits(e.value);
        if !f.is_finite() {
            return;
        }
        if id == RANGE_MOUSELOOK_YAW {
            b.mouse[0] = f;
        } else if id == RANGE_MOUSELOOK_PITCH {
            b.mouse[1] = f;
        } else if (RANGE_FP_YAW..=RANGE_FP_STRAFE).contains(&id) {
            b.axis[(id - RANGE_FP_YAW) as usize] = f;
        }
    }
}

/// The input the bank gave at tick t, None when t is not kept.
pub fn input_at(p: &Slot, t: u64) -> Option<&Input> {
    let i = (t % HIST as u64) as usize;
    if p.bank_valid != 0 && t != 0 && p.hist_tick[i] == t { Some(&p.hist[i]) } else { None }
}

/// The applied records through n into the bank (a new start, empty, HIST/2 back after a long gap).
pub fn bank_to(p: &mut Slot, slot: u32, n: u64) {
    let half = (HIST / 2) as u64;
    if p.bank_valid == 0 || n < p.bank_tick || n - p.bank_tick > half {
        p.bank = Bank::ZERO;
        p.bank_tick = n.saturating_sub(half);
        p.bank_valid = 1;
        STATE.bank_starts.bump();
    }
    let mut t = p.bank_tick + 1;
    while t <= n {
        let mut r = Record::ZERO;
        let have = c_api::record_applied(slot, t, &mut r) != 0;
        let mut input = Input::ZERO;
        if !have {
            STATE.norecord.bump();
        }
        fold(&mut p.bank, if have { Some(&r) } else { None }, t, &mut input);
        let i = (t % HIST as u64) as usize;
        p.hist[i] = input;
        p.hist_bank[i] = p.bank;
        p.hist_tick[i] = t;
        t += 1;
    }
    p.bank_tick = n;
}
