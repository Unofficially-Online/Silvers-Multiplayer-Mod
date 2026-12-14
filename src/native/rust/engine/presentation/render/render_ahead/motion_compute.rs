//! Update one ship from the step sample, carrying motion across a change of parent.
use x4::math::exp;

use super::state::STATE;
use super::types::{Item, LEAD, Pose, SNAP, SNAP_ANGLE, Ship, TAU, Vector};
use super::{arc_compute, c_api, poses_compute};

/// True when this place represented the same ship on the previous tick.
fn previous(ship: &Ship, item: &Item) -> bool {
    ship.id.get() == item.id.get() && ship.tick.get().wrapping_add(1) == c_api::issued()
}

/// The old body motion is still useful on the first sample in another zone.
fn motion(ship: &Ship, item: &Item, now: &Pose, carry: bool) -> (Vector, Vector) {
    if item.moved.get() != 0 {
        (item.dp.get(), item.w.get())
    } else if carry {
        let step = arc_compute::parent(ship.body.get(), &now.r);
        let turn = ship.w.get();
        c_api::count_carried();
        (step, turn)
    } else {
        ([0.0; 3], [0.0; 3])
    }
}

/// Start without a residual when the parent changes or the new prediction is too far away.
fn clear(ship: &Ship) {
    ship.cp.set([0.0; 3]);
    ship.cr.set([0.0; 3]);
}

/// Continue the previous arc to this horizon and retain its decayed difference from the new arc.
fn correct(ship: &Ship, next: &Pose, horizon: f64) {
    let keep = exp(-c_api::tick_dt() / TAU);
    let steps = 1.0 + horizon - ship.h.get();
    let (continued, _) = arc_compute::advance(ship.g.get(), ship.dp.get(), ship.w.get(), steps);
    let turn = c_api::turn_between(&continued.r, &next.r);
    for (i, angle) in turn.into_iter().enumerate() {
        ship.cp.set_at(i, keep * (ship.cp.at(i) + continued.t[i] - next.t[i]));
        ship.cr.set_at(i, keep * (ship.cr.at(i) + angle));
    }
    let jump = c_api::norm(&ship.cp.get());
    if jump > STATE.jump_max.get() {
        STATE.jump_max.set(jump);
    }
    if jump < SNAP && c_api::norm(&ship.cr.get()) < SNAP_ANGLE {
        return;
    }
    clear(ship);
    c_api::count_snap();
}

/// Publish one corrected prediction, its final rate and the original sample used by shots.
pub fn update(ship: &Ship, item: &Item, mut horizon: f64) {
    let same = previous(ship, item) && ship.parent.get() == item.parent.get();
    let had = previous(ship, item);
    let now = c_api::sample_pose(item);
    let (step, turn) = motion(ship, item, &now, had && !same);
    let speed = c_api::norm(&step);
    if horizon * speed > LEAD {
        horizon = LEAD / speed;
    }
    let (next, end) = arc_compute::advance(now, step, turn, horizon);
    if same {
        correct(ship, &next, horizon);
    } else {
        clear(ship);
    }
    ship.id.set(item.id.get());
    ship.tick.set(c_api::issued());
    ship.object.set(item.object.get());
    ship.parent.set(item.parent.get());
    ship.h.set(horizon);
    ship.g.set(next);
    ship.dp.set(end);
    ship.w.set(turn);
    ship.at.set(now.t);
    ship.step.set(step);
    for i in 0..3 {
        ship.body.set_at(i, c_api::dot_row(&step, &now.r, i));
    }
    let lead = c_api::norm(&poses_compute::lead(ship, 0.0, 1.0));
    if lead > STATE.lead_max.get() {
        STATE.lead_max.set(lead);
    }
}
