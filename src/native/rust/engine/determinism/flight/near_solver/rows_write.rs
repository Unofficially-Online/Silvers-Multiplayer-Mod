//! The near= part of the OWN_SOLVER frame row at step slot 6 (UI thread), which then wakes our thread, and the
//! near solver's own_solver_status fields (C: nsolv_free, nsolv_kind_part, nsolv_ship_row, nsolv_frame,
//! nsolv_status).
use core::ffi::c_int;

use x4::math::sqrt;
use x4::{Address, Ordering::SeqCst, Row};

use super::super::own_solver::c_api::{
    predict_advance, predict_angle, predict_distance, predict_dot3, predict_rates,
};
use super::super::own_solver::{NO_POSE, Pose, controller};
use super::c_api;
use super::state::STATE;
use super::types::{AHEAD, FRAME_ROOM, HORIZONS, JUMP, RING, SHIP_ROOM, Ship};

/// A ring place of a step.
fn ring(tick: u64) -> usize {
    (tick % RING as u64) as usize
}

/// A place freed: no block, no steps, no poses (C's nsolv_free).
pub fn free(s: &Ship) {
    s.block.store(0, SeqCst);
    s.tick[0].store(0, SeqCst);
    s.tick[1].store(0, SeqCst);
    for at in &s.poses {
        at.tick.set(0);
        at.pose.set(NO_POSE);
    }
    for ahead in &s.ahead {
        ahead.tick.store(0, SeqCst);
    }
}

/// One horizon's part of a ship's row: "/-" when its poses are missing, else how far off X4's pose then was, the
/// line and the curve, then the solver's pose ahead or "/-" (true when there is one) (C's nsolv_kind_part).
fn kind_part(row: &mut Row, s: &Ship, k: usize, tick: u64, now: &Pose) -> bool {
    let h = HORIZONS[k];
    let from = tick.wrapping_sub(h);
    let (f, p) = (ring(from), ring(from.wrapping_sub(1)));
    if s.poses[f].tick.get() != from || s.poses[p].tick.get() != from.wrapping_sub(1) {
        row.append_text("/-");
        return false;
    }
    let dt = c_api::predict_dt();
    let mut r = [0.0; 6];
    predict_rates(&s.poses[p].pose.get(), &s.poses[f].pose.get(), dt, &mut r);
    let mut a = s.poses[f].pose.get();
    let mut b = a;
    let mut line = r;
    line[3] = 0.0;
    line[4] = 0.0;
    line[5] = 0.0;
    predict_advance(&mut a, &line, dt * h as f64);
    for _ in 0..h {
        predict_advance(&mut b, &r, dt);
    }
    let then = s.poses[f].pose.get();
    row.append_text("/").append_general(predict_distance(&then, now), 3);
    row.append_text(",").append_general(predict_angle(&then.r, &now.r), 3);
    row.append_text("/").append_general(predict_distance(&a, now), 3);
    row.append_text("/").append_general(predict_distance(&b, now), 3);
    row.append_text(",").append_general(predict_angle(&b.r, &now.r), 3);
    if s.ahead[f].tick.load(SeqCst) == from as i64 {
        let g = s.ahead[f].pose.get()[k];
        row.append_text("/").append_general(predict_distance(&g, now), 3);
        row.append_text(",").append_general(predict_angle(&g.r, &now.r), 3);
        return true;
    }
    row.append_text("/-");
    false
}

/// A ship's part of the frame row: its block, own, speed, turn rate and the three horizons; 0 when it has none
/// (not copied this step: its place freed; a jump: its poses start anew) (C's nsolv_ship_row).
pub fn ship_row(s: &Ship, tick: u64, own: i32, out: &mut [u8]) -> c_int {
    let half = (tick & 1) as usize;
    if s.tick[half].load(SeqCst) != tick as i64 {
        if s.block.load(SeqCst) != 0 {
            free(s);
        }
        return 0;
    }
    let mut now = NO_POSE;
    if !c_api::pose_from_bank(c_api::pose_address(s.states.get(), half), &mut now) {
        return 0;
    }
    let (at, was, before) = (ring(tick), ring(tick.wrapping_sub(1)), ring(tick.wrapping_sub(2)));
    let dt = c_api::predict_dt();
    let mut v = [0.0; 6];
    s.poses[at].tick.set(tick);
    s.poses[at].pose.set(now);
    if s.poses[was].tick.get() != tick.wrapping_sub(1) {
        return 0;
    }
    predict_rates(&s.poses[was].pose.get(), &now, dt, &mut v);
    if s.poses[before].tick.get() == tick.wrapping_sub(2) {
        let mut b = [0.0; 6];
        predict_rates(&s.poses[before].pose.get(), &s.poses[was].pose.get(), dt, &mut b);
        let jump = sqrt(
            (v[0] - b[0]) * (v[0] - b[0]) + (v[1] - b[1]) * (v[1] - b[1]) + (v[2] - b[2]) * (v[2] - b[2]),
        );
        if jump.is_nan() || jump >= JUMP {
            for place in &s.poses {
                place.tick.set(0);
                place.pose.set(NO_POSE);
            }
            s.poses[at].tick.set(tick);
            s.poses[at].pose.set(now);
            return 0;
        }
    }
    if tick <= AHEAD + 1 {
        return 0;
    }
    let mut row = Row::continue_at(out);
    row.word("");
    row.append_hex((s.block.load(SeqCst) >> 4) as u32);
    row.append_text(",").append_int(own);
    row.append_text(":").append_general(sqrt(predict_dot3(&v, &v)), 4);
    row.append_text(":").append_general(sqrt(predict_dot3(&v[3..], &v[3..])), 3);
    let mut any = false;
    for k in 0..HORIZONS.len() {
        any |= kind_part(&mut row, s, k, tick, &now);
    }
    if any { row.length() } else { 0 }
}

/// The copies' mean time in microseconds.
fn copy_us() -> f64 {
    let copies = STATE.counters.copies.load(SeqCst);
    if copies != 0 { 1e-3 * STATE.counters.copy_ns.load(SeqCst) as f64 / copies as f64 } else { 0.0 }
}

/// The own ship's solver block: its controller's Agent's, read guarded; 0 when none (C's mine in nsolv_frame).
fn own_block() -> u64 {
    let c = controller();
    if c.is_null() {
        return 0;
    }
    match c.offset(c_api::AGENT_AT).read::<u64>() {
        Some(agent) if agent != 0 => {
            Address::new(agent as usize).offset(c_api::BLOCK_AT).read::<u64>().unwrap_or(0)
        }
        _ => 0,
    }
}

/// The near= part of step `tick`'s frame row, each ship's part in the room left (one that answers nothing is
/// cleared); then our thread is woken for the step (C's nsolv_frame).
pub fn frame(tick: u64, out: &mut [u8]) -> c_int {
    if !STATE.armed.is_set() || tick != c_api::issued_tick() || out.len() < FRAME_ROOM {
        return 0;
    }
    let mine = own_block();
    STATE.own.set(Address::new(mine as usize));
    let count = STATE.count.get() as usize;
    let ships = STATE.ships.iter().take(count).filter(|s| s.block.load(SeqCst) != 0).count() as u32;
    let mut row = Row::continue_at(out);
    row.key("near").append_uint(ships);
    row.append_text(":").append_fixed(STATE.thread.us.get(), 0);
    row.append_text(":").append_fixed(copy_us(), 1);
    for s in STATE.ships.iter().take(count) {
        if !row.has_room(SHIP_ROOM) {
            break;
        }
        let own = i32::from(s.block.load(SeqCst) != 0 && s.block.load(SeqCst) == mine);
        row.write_part(|rest| {
            let m = ship_row(s, tick, own, rest);
            if m > 0 {
                return m;
            }
            if let Some(first) = rest.first_mut() {
                *first = 0;
            }
            0
        });
    }
    if STATE.thread.handle.get().is_some() {
        STATE.counters.tick.swap(tick as i64, SeqCst);
        if let Some(event) = STATE.thread.event.get() {
            event.set();
        }
    }
    row.length()
}

/// The near solver's fields of own_solver_status (C's nsolv_status).
pub fn status(row: &mut Row) {
    let th = &STATE.thread;
    row.uint("near", if STATE.armed.is_set() { STATE.count.get() } else { 0 });
    row.ctext("stage", STATE.stage.get());
    row.i64("copies", STATE.counters.copies.load(SeqCst));
    row.i64("twice", STATE.counters.twice.load(SeqCst));
    row.i64("late", STATE.counters.late.load(SeqCst));
    row.fixed("copy_us", copy_us(), 1);
    row.u64("flown", th.flown.get());
    row.key("thread_us");
    row.append_fixed(if th.us_n.get() != 0 { th.us_sum.get() / th.us_n.get() as f64 } else { 0.0 }, 0);
    row.append_text("/").append_fixed(th.us_max.get(), 0);
}
