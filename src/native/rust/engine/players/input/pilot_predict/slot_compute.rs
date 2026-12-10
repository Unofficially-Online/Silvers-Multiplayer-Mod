//! One prediction step per enabled slot and admitted tick (frame.h's predict_slot_frame, predict_slot_reset,
//! predict_frame): sample, fit, check the prediction made h ticks ago, predict h ticks ahead, smooth the display
//! path and hand the shown pose to slot 10. UI thread, slot 6, after the pilot frame.
use x4::CText;
use x4::math::exp;

use super::c_api;
use super::camera_count;
use super::display_smooth::{offset_apply, smooth};
use super::model_fit::{calibrate, reset as model_reset, targets};
use super::model_run::{run, step};
use super::pose_measure::{advance, distance, rates};
use super::pose_read;
use super::prediction_verify;
use super::rotation_compose::angle;
use super::state::STATE;
use super::targets_future::future;
use super::types::{
    AXES, Entry, HORIZON_MAX, Model, Offset, PRESENT_ANGLE, PRESENT_POSITION, RING, Record, Slot, kind, mode,
};
use super::view_verify;

/// The ring entry of `tick`.
fn ring_index(tick: u64) -> usize {
    (tick % RING as u64) as usize
}

/// predict_slot_reset: the ring and the display correction cleared, no path end.
pub fn reset(p: &mut Slot) {
    p.ring = [Entry::ZERO; RING];
    p.correction = Offset::ZERO;
    p.have_end = 0;
    p.resets += 1;
}

/// predict_frame: one tick for every enabled slot, then the camera diagnostics; false (a failure counted) when the
/// tick is not the next admitted one.
pub fn frame(tick: u64) -> bool {
    if STATE.armed.get() == 0 {
        return false;
    }
    if tick == 0 || tick <= STATE.last_tick.get() || c_api::pilot_frame_tick() != tick {
        STATE.failures.fetch_add(1, x4::Ordering::SeqCst);
        STATE.stage.set(CText::of(c"tick"));
        return false;
    }
    let mut i = 0;
    while i < c_api::slot_count() {
        if STATE.slots.with_mut(|slots| slots[i as usize].enabled) != 0 {
            slot_frame(i, tick);
        }
        i += 1;
    }
    camera_count::sample();
    STATE.last_tick.set(tick);
    STATE.frames.set(STATE.frames.get() + 1);
    STATE.stage.set(CText::of(c"live"));
    true
}

/// predict_slot_frame for slot `index` (0-based).
fn slot_frame(index: u32, tick: u64) {
    STATE.slots.with_mut(|slots| slot_step(&mut slots[index as usize], index, tick));
}

/// One tick of one slot (C's predict_slot_frame body): the parts in C's order.
fn slot_step(p: &mut Slot, index: u32, tick: u64) {
    let now_at = ring_index(tick);
    let before = p.ring[ring_index(tick.wrapping_sub(1))];
    let saved = p.ring[now_at];
    let keep = saved.tick == tick && saved.predicted != 0;
    let now = &mut p.ring[now_at];
    *now = Entry::ZERO;
    now.tick = tick;
    if keep {
        now.predicted = 1;
        now.made = saved.made;
        now.pframe = saved.pframe;
        now.made_pose = saved.made_pose;
    }
    let applied = [c_api::slot_applied(index, 0), c_api::slot_applied(index, 1)];
    let driven = p.applied_known != 0
        && c_api::slot_driving(index) != 0
        && applied[0].wrapping_sub(p.applied_prev[0]) == 3
        && applied[1].wrapping_sub(p.applied_prev[1]) == 3;
    p.ring[now_at].driven = u32::from(driven);
    p.applied_prev = applied;
    p.applied_known = 1;
    p.present_ready = 0;
    let Some(sample) = pose_read::read(index) else {
        p.bad_reads += 1;
        reset(p);
        return;
    };
    let view = view_verify::check(p, c_api::slot_object(index), &sample.sim, sample.frame);
    let now = &mut p.ring[now_at];
    now.valid = 1;
    now.sim = sample.pose;
    now.frame = sample.frame;
    now.native = sample.native;
    p.samples += 1;
    if before.valid != 0 && before.tick == tick.wrapping_sub(1) {
        if before.frame != sample.frame {
            p.frame_changes += 1;
            reset(p);
            p.ring[now_at] = Entry { tick, valid: 1, sim: sample.pose, frame: sample.frame, ..Entry::ZERO };
            return;
        }
        let now = &mut p.ring[now_at];
        now.rates = rates(&before.sim, &sample.pose, c_api::tick_dt());
        now.rates_valid = 1;
        if before.rates_valid != 0 && driven {
            let raw = targets(&slot_record(index), &sample.limits);
            let now_rates = now.rates;
            calibrate(&mut p.model, &before.rates, &now_rates, &raw);
        } else if !driven {
            p.undriven += 1;
        }
    }
    let now = p.ring[now_at];
    prediction_verify::check(p, &now, STATE.horizon.get());
    if now.rates_valid == 0 {
        return;
    }
    predict_ahead(p, index, tick, &sample, view);
}

/// pilot_inputs' record applied to slot `index` (0-based) this tick.
fn slot_record(index: u32) -> Record {
    let mut record = Record::default();
    c_api::slot_record(index, &mut record);
    record
}

/// Predicts S(T+h): the model and dead reckoning, the display path, slot 10's hand-over and the ring entry the
/// prediction is for (C's predict_slot_frame after the check).
fn predict_ahead(p: &mut Slot, index: u32, tick: u64, sample: &pose_read::Sample, view: bool) {
    let now_rates = p.ring[ring_index(tick)].rates;
    let h = STATE.horizon.get() as usize;
    let mut raw = [[0.0; AXES]; HORIZON_MAX];
    let applied = (c_api::slot_driving(index) != 0).then(|| slot_record(index));
    let missing = future(index + 1, tick, &sample.limits, applied.as_ref(), &mut raw[..h]);
    p.missing_records += u64::from(missing);
    let (model, end_rates) = run(&p.model, &sample.pose, &now_rates, &raw[..h]);
    let mut frozen = Model::ZERO;
    model_reset(&mut frozen);
    let constant = [[0.0; AXES]; HORIZON_MAX];
    let (dead, _) = run(&frozen, &sample.pose, &now_rates, &constant[..h]);
    let end_ahead = tick.wrapping_add(h as u64);
    // Display: continue the previous path one step with the newest target.
    if p.have_end != 0 && p.end_tick.wrapping_add(1) == end_ahead {
        let mut continuation = p.end;
        let mut v = p.end_rates;
        step(&p.model, &mut v, &raw[h - 1]);
        advance(&mut continuation, &v, c_api::tick_dt());
        let tau_ms = STATE.tau_ms.get();
        let lambda = if tau_ms != 0 { exp(-1000.0 * c_api::tick_dt() / f64::from(tau_ms)) } else { 0.0 };
        if smooth(&mut p.correction, &continuation, &model, lambda) {
            p.snaps += 1;
        }
    } else {
        p.correction = Offset::ZERO;
    }
    let display = offset_apply(&model, &p.correction);
    p.end = model;
    p.end_rates = end_rates;
    p.end_tick = end_ahead;
    p.have_end = 1;
    p.display = display;
    p.display_tick = tick;
    if STATE.mode.get() == mode::PRESENT && view && index + 1 == c_api::gate_slot() {
        if distance(&display, &sample.pose) > PRESENT_POSITION
            || angle(&display.r, &sample.pose.r) > PRESENT_ANGLE
        {
            p.present_bounds += 1;
        } else {
            p.present_sim = sample.sim;
            p.present_shown = view_verify::floats(&display);
            p.present_tick = tick;
            p.present_ready = 1;
        }
    }
    let target = &mut p.ring[ring_index(end_ahead)];
    *target = Entry::ZERO;
    target.tick = end_ahead;
    target.predicted = 1;
    target.made = tick;
    target.pframe = sample.frame;
    target.made_pose[kind::MODEL] = model;
    target.made_pose[kind::DEAD] = dead;
    target.made_pose[kind::NONE] = sample.pose;
    target.made_pose[kind::DISPLAY] = display;
    p.predictions += 1;
}
