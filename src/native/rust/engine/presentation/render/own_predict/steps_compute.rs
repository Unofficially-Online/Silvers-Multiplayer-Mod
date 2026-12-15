//! The per-tick step of one slot (C's opred_slot_frame, slot 6): its sample, the models' learning and checks, the
//! prediction of the next h steps (the models, or X4's own flight for the own ship flown by hand), the lead, its
//! cap and the smoothing. The slot is borrowed only between the engine reads, the calls into render_display and the
//! solver join.
use core::ffi::{c_int, c_uint};

use x4::float::{to_u32_c, to_u64_c};
use x4::{Address, math};

use super::c_api::{self, PREDICTOR_DEAD, PREDICTOR_DISPLAY, PREDICTOR_MODEL, PREDICTOR_NONE};
use super::corrections_compute::{self, Bands};
use super::paths_compute::{self, RunEnds, RunStart};
use super::rates_compute::Ticks;
use super::record::Record;
use super::slot::{Entry, Offset, Pose, Slot};
use super::state::STATE;
use super::types::{
    AXES, BAND_ANGLE, BAND_FRACTION, BAND_MOTION, BAND_POSITION, CHANNELS, HORIZON_MAX, HORIZON_REACHED,
    HORIZON_STEPS, LEAD_ANGLE, LEAD_POSITION, PATH_AXIS, PATH_CHOSEN, PATH_DEAD, PATH_RATE, RAMP, RESET_DEAD,
    RESET_JUMP, RESET_PARENT, RESET_READ, RESET_SHIP, RING, SNAP_POSITION, SOFT, SOFT_STEPS, SPEED_RESUME,
    SPEED_SUSPEND, STALE_MOTION, TELEPORT, TELEPORT_STEPS, TRUST_LEAD, TRUST_POSITION,
};
use super::{
    axes_compute, banks_read, command_compute, held_compute, poses_compute, predictions_verify,
    rates_compute, records_find, slots_compute, sums_compute, views_read,
};

/// Slot `i`'s record for the time of `body` (never across a call into X4, render_display or a join).
fn with_slot<R>(i: usize, body: impl FnOnce(&mut Slot) -> R) -> R {
    STATE.slots.with_mut(|slots| body(&mut slots[i]))
}

/// The ring entry of step `t`.
fn ring_at(t: u64) -> usize {
    (t % RING as u64) as usize
}

/// The norm of the first three of `v` (the linear rates' speed, or the turn's).
fn norm3(v: &[f64]) -> f64 {
    let three = [v[0], v[1], v[2]];
    math::sqrt(c_api::dot3(&three, &three))
}

/// A step's sample of the slot's ship.
struct Sample {
    /// The simulated pose (continued when stale).
    pose: Pose,
    /// Its parent.
    parent: Address,
    /// The published pose block's floats.
    raw: [f32; 16],
    /// The sample held the previous one while the ship moved: continued.
    stale: bool,
    /// The same sample again: the ship stands.
    stopped: bool,
}

/// The lead drawn this step.
struct Lead {
    /// The pose predicted at the full horizon (the solver's where it drew).
    full: Pose,
    /// The pose shown (h_eff steps ahead, capped).
    shown: Pose,
    /// The body rates there.
    rates_end: [f64; AXES],
    /// The rate models' last change there.
    dv_end: [f64; AXES],
    /// The horizon in effect (ramped).
    h_eff: f64,
    /// The previous step's.
    previous: f64,
}

/// The previous display path continued to this step's end time, and the solver's own continuation to ask.
struct Continued {
    /// The continued pose.
    cont: Pose,
    /// The solver drew the step before too: its commands then and the newest, and that step's entry.
    again: Option<([[f64; CHANNELS]; HORIZON_STEPS + 1], Entry)>,
}

/// What the prediction carries from the runs to the lead.
struct Plan {
    /// The horizon (steps).
    h: c_uint,
    /// The controls are known and flight control is on.
    model: bool,
    /// The path drawn.
    path: c_int,
    /// The commands of the next h steps.
    u: [[f64; CHANNELS]; HORIZON_STEPS],
    /// This step's channels (zero unknown).
    u_now: [f64; CHANNELS],
    /// This step's body rates.
    rates: [f64; AXES],
    /// This step's change of every rate.
    dv_now: [f64; AXES],
    /// The models' full-horizon pose.
    full: Pose,
    /// Constant velocity's.
    dead: Pose,
    /// The h-step displacement per axis: axis model, rate model, constant velocity.
    disp: [[f64; AXES]; 3],
    /// The ship's speed (m/s).
    speed: f64,
    /// This step's channels, then the commands (the solver's).
    us: [[f64; CHANNELS]; HORIZON_STEPS + 1],
    /// The solver join asked.
    solver_wanted: bool,
}

/// One slot's step at `tick` (C's opred_slot_frame).
pub fn slot_frame(index: c_uint, tick: u64) {
    let i = index as usize;
    with_slot(i, |p| {
        p.ready = 0;
        p.checked_now = 0;
        p.missing_now = 0;
        p.raw_valid = 0;
        slots_compute::fold_applied(p, index + 1, tick);
    });
    let Some(sample) = sample(index, tick) else {
        return;
    };
    if !record(index, tick, &sample) {
        return;
    }
    predict(index, tick, &sample);
}

/// The sample and the reset it calls for; None: not sampled (the slot's parent cleared).
fn sample(index: c_uint, tick: u64) -> Option<Sample> {
    let i = index as usize;
    let before_at = ring_at(tick.wrapping_sub(1));
    let object = c_api::slot_object(index);
    let (own_object, own_parent) = with_slot(i, |p| (p.object, p.parent));
    let mut cause: c_int = -1;
    if c_api::slot_dead(index) != 0 || c_api::slot_resolved(index) == 0 || object.is_null() {
        cause = RESET_DEAD;
    } else if !own_object.is_null() && own_object != object {
        cause = RESET_SHIP;
    }
    let mut sample =
        Sample { pose: Pose::ZERO, parent: Address::NULL, raw: [0.0; 16], stale: false, stopped: false };
    let mut sampled = false;
    if cause != RESET_DEAD {
        sampled =
            views_read::read(object, &mut sample.raw).inspect(|view| sample.parent = view.parent).is_some()
                && c_api::pose_from_bank(&sample.raw, &mut sample.pose);
        if !sampled {
            cause = RESET_READ;
        } else if cause < 0 && !own_parent.is_null() && sample.parent != own_parent {
            let kept = with_slot(i, |p| {
                let mut before = p.ring[before_at];
                let kept = slots_compute::carry(p, &mut before, tick, &sample.pose);
                p.ring[before_at] = before;
                kept
            });
            cause = if kept { -1 } else { RESET_PARENT };
        } else if cause < 0
            && with_slot(i, |p| {
                p.ring[before_at].tick == tick.wrapping_sub(1) && p.ring[before_at].rates_valid != 0
            })
            && motion_check(i, tick, &mut sample)
        {
            cause = RESET_JUMP;
        }
    }
    if cause >= 0 && (cause != RESET_DEAD || !own_object.is_null()) {
        with_slot(i, |p| slots_compute::reset(p, cause as c_uint));
    }
    let flown = if cause == RESET_DEAD { Address::NULL } else { object };
    with_slot(i, |p| p.object = flown);
    let suit = !flown.is_null() && c_api::suit_of(flown) != 0;
    with_slot(i, |p| {
        super::suit_models::sample(p, sampled, suit);
        p.parent = if sampled { sample.parent } else { Address::NULL };
    });
    sampled.then_some(sample)
}

/// A sample that holds the previous one: the ship stands (stop rule: the continued step taken back) or the step is
/// continued once (stale); else true for a jump beyond the teleport bound.
fn motion_check(i: usize, tick: u64, sample: &mut Sample) -> bool {
    let before_at = ring_at(tick.wrapping_sub(1));
    let (before, sim_floats) = with_slot(i, |p| (p.ring[before_at], p.sim_floats));
    let mut expected = before.sim;
    c_api::advance(&mut expected, &before.rates, c_api::tick_dt());
    let step = norm3(&before.rates) * c_api::tick_dt();
    if STATE.stop_rule.get() != 0 && before.synthetic != 0 && poses_compute::same(&sample.raw, &sim_floats) {
        with_slot(i, |p| {
            p.ring[before_at].sim = sample.pose;
            p.ring[before_at].rates = [0.0; AXES];
            p.stopped += 1;
        });
        sample.stopped = true;
    } else if before.synthetic == 0 && step > STALE_MOTION && poses_compute::same(&sample.raw, &sim_floats) {
        sample.stale = true;
        sample.pose = expected;
        with_slot(i, |p| p.stale += 1);
    } else if c_api::distance(&expected, &sample.pose) > TELEPORT + TELEPORT_STEPS * step {
        return true;
    }
    false
}

/// Records the sample in the entry of `tick` with the controls and the autopilot, learns from it, checks the
/// predictions due; false: no rates yet (shown as simulated).
fn record(index: c_uint, tick: u64, sample: &Sample) -> bool {
    let i = index as usize;
    let slot = index + 1;
    let (before_at, now_at) = (ring_at(tick.wrapping_sub(1)), ring_at(tick));
    let (mut u, mut flight) = with_slot(i, |p| {
        let now = &mut p.ring[now_at];
        if now.tick != tick {
            *now = Entry::ZERO;
            now.tick = tick;
        }
        now.valid = 1;
        now.sim = sample.pose;
        now.rates_valid = 0;
        now.synthetic = c_uint::from(sample.stale);
        p.samples += 1;
        (now.u, now.flight)
    });
    let u_valid = banks_read::controls(slot, &mut u, &mut flight);
    let autopilot = banks_read::autopilot(slot) == 1;
    with_slot(i, |p| {
        let now = &mut p.ring[now_at];
        now.u = u;
        now.flight = flight;
        now.u_valid = c_uint::from(u_valid);
        now.autopilot = c_uint::from(autopilot);
        let ap = STATE.turns_rule.get() != 0 && autopilot;
        for rate in p.rate.iter_mut() {
            rate.ap = c_uint::from(ap);
        }
        let before = p.ring[before_at];
        if before.tick == tick.wrapping_sub(1) && before.valid != 0 {
            let mut rates = [0.0; AXES];
            c_api::rates_between(&before.sim, &sample.pose, c_api::tick_dt(), &mut rates);
            p.ring[now_at].rates = rates;
            p.ring[now_at].rates_valid = 1;
        }
        learn(p, tick, before_at, now_at);
        let now = p.ring[now_at];
        if now.synthetic == 0 {
            predictions_verify::check(p, &now);
            paths_compute::rate_score(p, &now);
        }
        // sim_floats: the block as sampled (slot 10 finds it there); p.sim: the pose predicted from.
        p.sim = sample.pose;
        poses_compute::floats(&sample.pose, &mut p.sim_floats);
        if sample.stale {
            for a in 0..3 {
                p.sim_floats[a] = sample.raw[a];
                for j in 0..3 {
                    p.sim_floats[3 * (a + 1) + j] = sample.raw[4 * (a + 1) + j];
                }
            }
        }
        if now.rates_valid == 0 {
            p.display = sample.pose;
            poses_compute::floats(&sample.pose, &mut p.shown);
            p.end_rates = [0.0; AXES];
            p.end = sample.pose;
            p.have_end = 0;
            p.horizon_steps = 0.0;
            // The next tick starts its path afresh.
            p.correction = Offset::ZERO;
            p.band = Offset::ZERO;
            p.display_tick = tick;
            p.ready = 1;
            p.lead_now_ang = 0.0;
            p.lead_now_pos = 0.0;
            return false;
        }
        true
    })
}

/// Learns from this authoritative tick (flight control on at both ends): the command model, the axes, the rates.
fn learn(p: &mut Slot, tick: u64, before_at: usize, now_at: usize) {
    let before = p.ring[before_at];
    let now = p.ring[now_at];
    let have_before = before.tick == tick.wrapping_sub(1) && before.valid != 0;
    let driven = have_before
        && before.u_valid != 0
        && now.u_valid != 0
        && before.flight != 0
        && now.flight != 0
        && now.synthetic == 0
        && before.synthetic == 0;
    if driven {
        command_compute::learn(&mut p.command, &before.u, &p.features, &now.u);
    }
    if driven && before.rates_valid != 0 && now.rates_valid != 0 {
        for a in 0..AXES {
            axes_compute::learn(&mut p.axis[a], a as u32, before.rates[a], &before.u, &now.u, now.rates[a]);
        }
    }
    let before2 = p.ring[ring_at(tick.wrapping_sub(2))];
    if driven
        && tick >= 2
        && before2.tick == tick - 2
        && before2.valid != 0
        && before2.u_valid != 0
        && before2.flight != 0
        && before2.rates_valid != 0
        && before2.synthetic == 0
        && before.rates_valid != 0
        && now.rates_valid != 0
    {
        for a in 0..AXES {
            let ticks = Ticks {
                v2: before2.rates[a],
                v1: before.rates[a],
                v0: now.rates[a],
                u2: &before2.u,
                u1: &before.u,
                u0: &now.u,
            };
            rates_compute::learn(&mut p.rate[a], a as u32, &ticks);
        }
    }
}

/// The runs of the next h steps (full, constant velocity, the per-axis candidates) and the solver's commands.
fn runs(p: &mut Slot, index: c_uint, tick: u64, pose: &Pose) -> Plan {
    let now = p.ring[ring_at(tick)];
    let before = p.ring[ring_at(tick.wrapping_sub(1))];
    let h = STATE.arming.horizon.get();
    let rows = h as usize;
    let model = now.u_valid != 0 && now.flight != 0;
    let u_now = if now.u_valid != 0 { now.u } else { [0.0; CHANNELS] };
    let mut u = [[0.0; CHANNELS]; HORIZON_STEPS];
    p.missing_now = u64::from(paths_compute::future(p, index + 1, tick, h, &u_now, &mut u));
    p.missing += p.missing_now;
    let speed = norm3(&now.rates);
    // The rate models' state: this tick's change of every rate (none after a reset).
    let mut dv_now = [0.0; AXES];
    if before.tick == tick.wrapping_sub(1) && before.valid != 0 && before.rates_valid != 0 {
        for a in 0..AXES {
            dv_now[a] = now.rates[a] - before.rates[a];
        }
    }
    let path = if model { PATH_CHOSEN } else { PATH_DEAD };
    STATE.run_from.set(tick);
    let start = RunStart { pose, v: &now.rates, dv: Some(&dv_now) };
    let steps = f64::from(h);
    let (mut full, mut dead, mut scratch) = (Pose::ZERO, Pose::ZERO, Pose::ZERO);
    let mut disp = [[0.0; AXES]; 3];
    let mut nonfinite = p.nonfinite;
    let ends = RunEnds { v: None, dv: None, disp: None, nonfinite: Some(&mut nonfinite) };
    paths_compute::run(p, path, &start, &u[..rows], steps, &mut full, ends);
    p.nonfinite = nonfinite;
    let dead_start = RunStart { pose, v: &now.rates, dv: None };
    let [disp_axis, disp_rate, disp_dead] = &mut disp;
    let ends = RunEnds { v: None, dv: None, disp: Some(disp_dead), nonfinite: None };
    paths_compute::run(p, PATH_DEAD, &dead_start, &[], steps, &mut dead, ends);
    // The candidates of the per-axis choice, scored when tick+h arrives (rate_score).
    let ends = RunEnds { v: None, dv: None, disp: Some(disp_axis), nonfinite: None };
    let axis_path = if model { PATH_AXIS } else { PATH_DEAD };
    paths_compute::run(p, axis_path, &start, &u[..rows], steps, &mut scratch, ends);
    let ends = RunEnds { v: None, dv: None, disp: Some(disp_rate), nonfinite: None };
    let rate_path = if model { PATH_RATE } else { PATH_DEAD };
    paths_compute::run(p, rate_path, &start, &u[..rows], steps, &mut scratch, ends);
    // The own ship flown by hand: X4's own flight instead of the models (own_solver).
    let solver_wanted = p.own != 0
        && model
        && now.autopilot == 0
        && now.synthetic == 0
        && (1..=HORIZON_MAX).contains(&h)
        && STATE.joins.solver_path.get().is_some();
    let mut us = [[0.0; CHANNELS]; HORIZON_STEPS + 1];
    if solver_wanted {
        let sums = sums_compute::sums(&p.held, &u_now, &mut p.sums_differ);
        let mut held = p.held;
        us[0] = u_now;
        us[1..=rows].copy_from_slice(&u[..rows]);
        for k in 0..rows {
            let mut record = Record::ZERO;
            if records_find::pending(index + 1, true, tick + 1 + k as u64, Some(&mut record)) {
                held_compute::fold(&mut held, &record, None, None);
            }
            sums_compute::mouse(&p.held, &u_now, &held, sums, &mut us[1 + k]);
        }
    }
    Plan { h, model, path, u, u_now, rates: now.rates, dv_now, full, dead, disp, speed, us, solver_wanted }
}

/// The step's prediction: the runs, the solver, the lead and its cap, the smoothing, the drawn pose and the
/// predictions stored for tick + h.
fn predict(index: c_uint, tick: u64, sample: &Sample) {
    let i = index as usize;
    let pose = &sample.pose;
    let plan = with_slot(i, |p| runs(p, index, tick, pose));
    let mut solved = [Pose::ZERO; HORIZON_STEPS + 2];
    let solver = match STATE.joins.solver_path.get() {
        Some(path) if plan.solver_wanted => c_api::solver_path_call(
            path,
            tick,
            plan.h,
            &plan.u_now,
            &plan.us[1..],
            pose,
            &plan.rates,
            false,
            &mut solved,
        ),
        _ => false,
    };
    let mut lead = with_slot(i, |p| lead_shown(p, tick, &plan, pose, solver, &solved));
    // The position lead's cap near large objects.
    let lead_m = c_api::distance(&lead.shown, pose);
    let clear =
        if solver { 1 } else { c_api::clear_of(sample.parent, c_api::slot_object(index), &pose.p, lead_m) };
    let ended = with_slot(i, |p| {
        p.clear[if clear < 0 {
            0
        } else if clear != 0 {
            2
        } else {
            1
        }] += 1;
        if clear >= 0 || tick >= p.carry_until {
            p.cap = corrections_compute::cap_step(p.cap, lead_m, clear > 0, plan.speed * c_api::tick_dt());
        }
        if corrections_compute::cap_apply(&mut lead.shown, pose, p.cap) {
            p.capped += 1;
        }
        (p.have_end != 0).then(|| continuation(p, tick, &plan, &lead, solver))
    });
    let mut cont = None;
    if let Some(Continued { cont: mut continued, again }) = ended {
        if let (Some((then, before)), Some(path)) = (again, STATE.joins.solver_path.get()) {
            let mut before_solved = [Pose::ZERO; HORIZON_STEPS + 2];
            let h = plan.h;
            if before.rates_valid != 0
                && c_api::solver_path_call(
                    path,
                    tick - 1,
                    h + 1,
                    &before.u,
                    &then,
                    &before.sim,
                    &before.rates,
                    true,
                    &mut before_solved,
                )
            {
                let mut ignored = [0.0; AXES];
                let steps = 1.0 + lead.h_eff;
                poses_compute::along(
                    &before.sim,
                    &before_solved[..h as usize + 1],
                    steps,
                    &mut continued,
                    &mut ignored,
                );
                let cap = with_slot(i, |p| p.cap);
                corrections_compute::cap_apply(&mut continued, pose, cap);
            }
        }
        cont = Some(continued);
    }
    let display = with_slot(i, |p| finish(p, tick, &plan, &lead, cont.as_ref(), solver, pose));
    let autopilot = banks_read::autopilot(index + 1);
    with_slot(i, |p| store(p, tick, &plan, &lead, &display, autopilot, sample));
}

/// The lead's target and the shown run (C's switches, rate mask, suspension, bounds, trust, the h_eff ramp).
fn lead_shown(p: &mut Slot, tick: u64, plan: &Plan, pose: &Pose, solver: bool, solved: &[Pose]) -> Lead {
    let h = plan.h;
    let mut full = plan.full;
    if solver {
        full = solved[h as usize - 1];
        STATE.joins.solver_drawn.bump();
    }
    if p.own != 0 && c_uint::from(solver) != p.solver_was {
        p.solver_was = c_uint::from(solver);
        p.soft_until = tick + SOFT_STEPS;
        STATE.joins.solver_switches.bump();
        p.switched = tick;
    }
    p.rate_mask = 0;
    if plan.model {
        for a in 0..AXES {
            if rates_compute::usable(&p.rate[a]) {
                p.rate_mask |= 1 << a;
                p.rate[a].used += 1;
            }
        }
    }
    p.predictions += 1;
    // No lead at superhighway speeds (hysteresis), with the model off constant velocity or a turn beyond the bound.
    if p.suspended == 0 && plan.speed > SPEED_SUSPEND {
        p.suspended = 1;
        p.suspends += 1;
    } else if p.suspended != 0 && plan.speed < SPEED_RESUME {
        p.suspended = 0;
    }
    let mut bounded =
        c_api::distance(&full, &plan.dead) > LEAD_POSITION || c_api::angle(&full.r, &pose.r) > LEAD_ANGLE;
    // Trust: a prediction that came due further off than the bound stops the lead for 2h steps.
    if p.checked_now != 0 && p.last_pos > TRUST_POSITION + TRUST_LEAD * c_api::distance(&full, pose) {
        if tick >= p.distrust_until {
            p.distrusts += 1;
        }
        p.distrust_until = tick + u64::from(2 * h);
    }
    if tick < p.distrust_until {
        bounded = true;
        p.distrusted += 1;
    }
    // X4's own flight is not a model that can be lost: its lead never stops.
    if solver {
        bounded = false;
    }
    if bounded {
        p.bounded += 1;
    }
    if solver && p.suit != 0 {
        p.suit_solver = p.suit_solver.wrapping_add(1);
    }
    let suit_off = p.suit != 0 && STATE.suit_mode.get() == super::suit_models::OFF;
    let target = if p.suspended != 0 || bounded || suit_off { 0.0 } else { f64::from(h) };
    let previous = p.horizon_steps;
    let mut h_eff = previous;
    if h_eff < target {
        h_eff += RAMP;
        if h_eff > target {
            h_eff = target;
        }
    } else if h_eff > target {
        h_eff -= RAMP;
        if h_eff < target {
            h_eff = target;
        }
    }
    let mut lead =
        Lead { full, shown: Pose::ZERO, rates_end: [0.0; AXES], dv_end: [0.0; AXES], h_eff, previous };
    let start = RunStart { pose, v: &plan.rates, dv: Some(&plan.dv_now) };
    let mut nonfinite = p.nonfinite;
    let ends = RunEnds {
        v: Some(&mut lead.rates_end),
        dv: Some(&mut lead.dv_end),
        disp: None,
        nonfinite: Some(&mut nonfinite),
    };
    paths_compute::run(p, plan.path, &start, &plan.u[..h as usize], h_eff, &mut lead.shown, ends);
    p.nonfinite = nonfinite;
    if solver {
        if h_eff > 0.0 {
            poses_compute::along(pose, &solved[..h as usize], h_eff, &mut lead.shown, &mut lead.rates_end);
        }
        lead.dv_end = [0.0; AXES];
    }
    lead
}

/// The previous display path continued to this step's end time on the newest command (run_from moves to it).
fn continuation(p: &mut Slot, tick: u64, plan: &Plan, lead: &Lead, solver: bool) -> Continued {
    let h = plan.h as usize;
    let mut steps = 1.0 + lead.h_eff - lead.previous;
    if steps < 0.0 {
        steps = 0.0;
    }
    let last =
        if lead.h_eff > 0.0 { plan.u[to_u32_c(math::ceil(lead.h_eff)) as usize - 1] } else { plan.u_now };
    STATE.run_from.set(tick.wrapping_sub(1).wrapping_add(to_u64_c(math::ceil(lead.previous))));
    let (end, end_rates, end_dv) = (p.end, p.end_rates, p.end_dv);
    let start = RunStart { pose: &end, v: &end_rates, dv: Some(&end_dv) };
    let mut cont = Pose::ZERO;
    let mut nonfinite = p.nonfinite;
    let ends = RunEnds { v: None, dv: None, disp: None, nonfinite: Some(&mut nonfinite) };
    paths_compute::run(p, plan.path, &start, &[last], steps, &mut cont, ends);
    p.nonfinite = nonfinite;
    // Drawn by the solver a step ago too: from that step's state with the commands expected then, and the newest.
    let before = p.ring[ring_at(tick.wrapping_sub(1))];
    let again = (solver
        && p.solver_tick == tick.wrapping_sub(1)
        && p.solver_h == plan.h
        && before.tick == tick.wrapping_sub(1)
        && before.u_valid != 0)
        .then(|| {
            let mut then = [[0.0; CHANNELS]; HORIZON_STEPS + 1];
            then[..h].copy_from_slice(&p.solver_u[..h]);
            then[h] = plan.us[h];
            (then, before)
        });
    Continued { cont, again }
}

/// The smoothing towards the shown pose (or none without a previous path), the drawn pose and the slot's end.
fn finish(
    p: &mut Slot,
    tick: u64,
    plan: &Plan,
    lead: &Lead,
    cont: Option<&Pose>,
    solver: bool,
    pose: &Pose,
) -> Pose {
    if let Some(cont) = cont {
        let tau_ms = STATE.arming.tau_ms.get();
        let soft = if tick < p.soft_until { SOFT } else { 1.0 };
        let lambda = if tau_ms != 0 {
            math::exp(-1000.0 * c_api::tick_dt() / (f64::from(tau_ms) * soft))
        } else {
            0.0
        };
        let spin = norm3(&plan.rates[3..]);
        let switched = p.switched == tick;
        let motion = if STATE.smooth_rule.get() != 0 { BAND_MOTION } else { BAND_FRACTION };
        let bands = Bands {
            lambda,
            snap_position: SNAP_POSITION + plan.speed * c_api::tick_dt(),
            band_position: if switched {
                0.0
            } else {
                BAND_POSITION + motion * plan.speed * c_api::tick_dt()
            },
            band_angle: if switched { 0.0 } else { BAND_ANGLE + BAND_FRACTION * spin * c_api::tick_dt() },
        };
        let snapped = corrections_compute::smooth(&mut p.correction, cont, &lead.shown, &bands);
        if snapped {
            p.snaps += 1;
        }
        p.band = if STATE.ramp_rule.get() != 0 && !snapped {
            corrections_compute::band_part(cont, &lead.shown, bands.band_position, bands.band_angle)
        } else {
            Offset::ZERO
        };
    } else {
        p.correction = Offset::ZERO;
        p.band = Offset::ZERO;
    }
    let mut display = Pose::ZERO;
    c_api::offset_apply(&lead.shown, &p.correction, &mut display);
    STATE.run_from.set(0);
    let h = plan.h as usize;
    if solver {
        p.solver_tick = tick;
        p.solver_h = plan.h;
        p.solver_u[..h].copy_from_slice(&plan.us[1..=h]);
    }
    p.end = lead.shown;
    p.end_rates = lead.rates_end;
    p.end_dv = lead.dv_end;
    p.horizon_steps = lead.h_eff;
    p.have_end = 1;
    p.display = display;
    poses_compute::floats(&display, &mut p.shown);
    p.display_tick = tick;
    p.ready = 1;
    p.lead_now_pos = c_api::distance(&display, pose);
    p.lead_now_ang = c_api::angle(&display.r, &pose.r);
    display
}

/// The row's raw part, the lead's statistics and the predictions stored for tick + h.
fn store(
    p: &mut Slot,
    tick: u64,
    plan: &Plan,
    lead: &Lead,
    display: &Pose,
    autopilot: c_uint,
    sample: &Sample,
) {
    p.raw_autopilot = autopilot;
    p.raw_sample = if sample.stale {
        1
    } else if sample.stopped {
        2
    } else {
        0
    };
    p.raw_valid = 1;
    let now = p.ring[ring_at(tick)];
    p.raw_flight = if now.u_valid != 0 { now.flight } else { 2 };
    p.raw_u = plan.u_now;
    p.raw_v = now.rates;
    c_api::rates_between(&sample.pose, display, 1.0, &mut p.raw_lead);
    poses_compute::stat_add(&mut p.lead_pos, p.lead_now_pos, None);
    poses_compute::stat_add(&mut p.lead_ang, p.lead_now_ang, None);
    let target = &mut p.ring[ring_at(tick + u64::from(plan.h))];
    *target = Entry::ZERO;
    target.tick = tick + u64::from(plan.h);
    target.predicted = 1;
    target.made = tick;
    target.made_old = plan.full;
    target.old_valid = 1;
    target.made_pose[PREDICTOR_MODEL] = lead.full;
    target.made_pose[PREDICTOR_DEAD] = plan.dead;
    target.made_pose[PREDICTOR_NONE] = sample.pose;
    target.made_pose[PREDICTOR_DISPLAY] = *display;
    target.display_valid = c_uint::from(math::fabs(lead.h_eff - f64::from(plan.h)) < HORIZON_REACHED);
    target.disp = plan.disp;
    target.disp_valid = c_uint::from(plan.model);
}
