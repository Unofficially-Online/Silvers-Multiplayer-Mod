//! A slot's reset, its carry over a zone border, and the folds of the records applied since its last step.
use core::ffi::c_uint;

use x4::math;

use super::c_api::{self, STOCK_RING, WHEEL_RANGE_ID};
use super::record::Record;
use super::slot::{Entry, Held, Offset, Pose, Slot};
use super::state::STATE;
use super::types::{CARRY_CLEAR, CARRY_MIN, HORIZON_MAX, LEAD_POSITION, RESETS, RING, SPEED_SUSPEND};
use super::{channels_find, held_compute, records_find};

/// Resets a slot's prediction for `cause` (C's opred_reset; OPRED_RESETS or more: not counted).
pub fn reset(p: &mut Slot, cause: c_uint) {
    p.ring = [Entry::ZERO; RING];
    p.correction = Offset::ZERO;
    p.band = Offset::ZERO;
    p.have_end = 0;
    p.horizon_steps = 0.0;
    p.ready = 0;
    p.prev_valid = 0;
    p.suspended = 0;
    p.cap = LEAD_POSITION;
    p.distrust_until = 0;
    if (cause as usize) < RESETS {
        p.resets[cause as usize] += 1;
    }
}

/// Over a zone border at `tick` (C's opred_carry; before: the step before, in the old zone; pose: now, in the new
/// one): `before` moved into the new zone by its own rates, the old zone's predictions dropped; true: lead kept.
pub fn carry(p: &mut Slot, before: &mut Entry, tick: u64, pose: &Pose) -> bool {
    if STATE.zones_rule.get() == 0
        || before.tick != tick.wrapping_sub(1)
        || before.valid == 0
        || before.rates_valid == 0
        || before.synthetic != 0
    {
        return false;
    }
    let linear = [before.rates[0], before.rates[1], before.rates[2]];
    let speed = math::sqrt(c_api::dot3(&linear, &linear));
    let flown_over = (CARRY_MIN..=SPEED_SUSPEND).contains(&speed);
    if !flown_over {
        return false;
    }
    let mut w = [0.0; 3];
    let mut e = [0.0; 9];
    for i in 0..3 {
        w[i] = -before.rates[3 + i] * c_api::tick_dt();
    }
    c_api::exp(&w, &mut e);
    c_api::mul(&e, &pose.r, &mut before.sim.r);
    // predict_advance, undone.
    c_api::orthonormalize(&mut before.sim.r);
    for i in 0..3 {
        before.sim.p[i] = pose.p[i]
            - (before.rates[0] * before.sim.r[i]
                + before.rates[1] * before.sim.r[3 + i]
                + before.rates[2] * before.sim.r[6 + i])
                * c_api::tick_dt();
    }
    before.synthetic = 1;
    // Predicted in the old zone.
    for t in tick..=tick + u64::from(HORIZON_MAX) {
        let ahead = &mut p.ring[(t % RING as u64) as usize];
        if ahead.tick == t {
            ahead.disp_valid = 0;
            ahead.display_valid = 0;
            ahead.predicted = 0;
        }
    }
    p.have_end = 0;
    p.prev_valid = 0;
    p.frame_rot_valid = 0;
    p.correction = Offset::ZERO;
    p.carry_until = tick + CARRY_CLEAR;
    p.carried += 1;
    true
}

/// Folds the records applied since the slot's last step into its held controls and features (C's
/// opred_fold_applied; a gap over half the ring restarts them; a step without a record ends the wheel's impulse).
pub fn fold_applied(p: &mut Slot, slot: c_uint, tick: u64) {
    if p.held_tick == 0 || tick <= p.held_tick || tick - p.held_tick > STOCK_RING / 2 {
        p.held = Held::ZERO;
        p.held_tick = tick.wrapping_sub(1);
    }
    let mut t = p.held_tick.wrapping_add(1);
    while t <= tick {
        let mut record = Record::ZERO;
        if records_find::applied(slot, t, Some(&mut record)) {
            held_compute::fold(&mut p.held, &record, Some(&mut p.actions), Some(&mut p.edges));
        } else {
            let wheel = channels_find::index(c_api::replay_ranges(), WHEEL_RANGE_ID);
            if wheel >= 0 {
                p.held.range[wheel as usize] = 0.0;
            }
        }
        t += 1;
    }
    p.held_tick = tick;
    held_compute::features(&p.held, &mut p.features);
}
