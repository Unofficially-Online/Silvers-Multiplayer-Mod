//! The rows: this step's OWN_SOLVER row with its replays and paths scored, the replay data (what X4 put in, the
//! state in parts) and the status row (C: osolv_score, osolv_pair, osolv_frame, osolv_delta_text,
//! osolv_dump_text, osolv_status).
// C's index loops kept as written.
#![allow(clippy::needless_range_loop)]
use core::ffi::c_int;

use x4::math::isfinite;
use x4::{CText, Row};

use super::c_api;
use super::call_latch::{between, controller, deltas, post, posts, ring_of, work};
use super::clock_compute::now_us;
use super::drive_read::drive;
use super::replay_compute::{chain, limit, predict, replay};
use super::state::STATE;
use super::step_compute::{bits_equal, wanted};
use super::types::{
    BLOCK_BYTES, KIND_CHAN, KIND_NAMES, KIND_NOW, KIND_PEND, KIND_REAL, KIND_SHOWN, KIND_WANT, KINDS,
    NO_POSE, PART, Pose, RING, SolverState,
};

/// One check of a kind scored: its errors summed and their largest kept (C's osolv_score).
fn score(kind: usize, p: f64, a: f64, exact: bool) {
    if !isfinite(p) || !isfinite(a) {
        return;
    }
    let mut stats = STATE.stats.get();
    let s = &mut stats[kind];
    s.n += 1;
    s.exact += u64::from(exact);
    s.sum_p += p;
    s.sum_a += a;
    if p > s.max_p {
        s.max_p = p;
    }
    if a > s.max_a {
        s.max_a = a;
    }
    STATE.stats.set(stats);
}

/// ` name=p/a`, or ` name=-` without the check, continuing a row in `out` (C's osolv_pair).
pub fn pair(out: &mut [u8], name: &str, have: bool, p: f64, a: f64) -> c_int {
    let mut row = Row::continue_at(out);
    row.key(name);
    pair_value(&mut row, have, p, a)
}

/// `pair` for a C caller's name: a NULL name prints "(null)=" as C's status_key does.
pub fn pair_c(out: &mut [u8], name: CText, have: bool, p: f64, a: f64) -> c_int {
    let mut row = Row::continue_at(out);
    row.word_ctext(name).append_text("=");
    pair_value(&mut row, have, p, a)
}

/// `p/a` or `-` after the pair's key; the row's length.
fn pair_value(row: &mut Row<'_>, have: bool, p: f64, a: f64) -> c_int {
    if have {
        row.append_general(p, 4).append_text("/").append_general(a, 4);
    } else {
        row.append_text("-");
    }
    row.length()
}

/// The step's row is due: armed with 'observe' on a seated slot, after opred_frame(tick) (C's osolv_frame's
/// first test; out stays untouched otherwise).
pub fn frame_ready(tick: u64) -> bool {
    let slot = c_api::stats_slot();
    STATE.switches.armed.is_set()
        && STATE.switches.checks.is_set()
        && slot != 0
        && slot <= c_api::pilot_slots()
        && tick != 0
        && tick == c_api::opred_last_tick()
}

/// A pose from a state's pose floats; false when the floats are no pose.
fn pose_of(state: usize, out: &mut Pose) -> bool {
    c_api::pose_from_bank(&posts().with_mut(|p| p[state].pose), out)
}

/// The errors of each kind of check this step, and whether the 'real' replay matched bit for bit.
struct Checks {
    /// The kind was checked.
    have: [bool; KINDS],
    /// Its position and angle error.
    err: [[f64; 2]; KINDS],
    /// The 'real' replay's pose equals X4's.
    exact: bool,
}

/// The two replays from h steps back against X4's pose now.
fn check_replays(tick: u64, h: u64, post_at: usize, now: &Pose, checks: &mut Checks) {
    for kind in KIND_REAL..=KIND_WANT {
        let mut pose = NO_POSE;
        if replay(tick - h, tick, kind) && c_api::pose_from_bank(&work().with_mut(|w| w[0].pose), &mut pose) {
            checks.have[kind] = true;
            checks.err[kind] = [c_api::predict_distance(&pose, now), c_api::predict_angle(&pose.r, &now.r)];
            let same = work().with_mut(|w| posts().with_mut(|p| bits_equal(&w[0].pose, &p[post_at].pose)));
            if kind == KIND_REAL {
                checks.exact = same;
            }
            score(kind, checks.err[kind][0], checks.err[kind][1], same);
        }
    }
}

/// The two paths from h steps back, by the recorded commands and by the command model (own_predict's, in the
/// kept C part), against X4's pose now.
fn check_paths(from: u64, h: usize, now: &Pose, checks: &mut Checks) {
    let mut u = [[[0.0f64; 7]; 30]; 2];
    let mut path = [NO_POSE; RING];
    let mut ready = [0 as c_int; 2];
    c_api::commands(from, h as u32, &mut u, &mut ready);
    let base_u = c_api::opred_base_u(from);
    for i in 0..2 {
        if ready[i] != 0 && predict(from, h, &base_u, &u[i][..h], &mut path) {
            let kind = if i != 0 { KIND_PEND } else { KIND_CHAN };
            checks.have[kind] = true;
            checks.err[kind] =
                [c_api::predict_distance(&path[h - 1], now), c_api::predict_angle(&path[h - 1].r, &now.r)];
            score(kind, checks.err[kind][0], checks.err[kind][1], false);
        }
    }
}

/// The time each part took, summed when the step was usable.
fn time_parts(usable: bool) {
    let timing = &STATE.timing;
    if !usable {
        return;
    }
    timing.us_n.bump();
    let (us, mut sum, mut max) = (timing.us.get(), timing.us_sum.get(), timing.us_max.get());
    for i in 0..4 {
        sum[i] += us[i];
        if us[i] > max[i] {
            max[i] = us[i];
        }
    }
    timing.us_sum.set(sum);
    timing.us_max.set(max);
}

/// This step's row, after opred_frame(tick): the replays and paths from h steps back scored against X4's pose
/// (C's osolv_frame after its first test).
pub fn frame(tick: u64, row: &mut Row) {
    let h = c_api::opred_horizon();
    let started = now_us();
    STATE.counters.frames.bump();
    let post_now = post(tick);
    let d = between(tick);
    let mut now = NO_POSE;
    let mut checks = Checks { have: [false; KINDS], err: [[0.0; 2]; KINDS], exact: false };
    let usable = post_now.is_some()
        && h != 0
        && h as usize <= RING - 2
        && !STATE.switches.failed.is_set()
        && pose_of(post_now.expect("post"), &mut now);
    let mut part = now_us();
    if usable && tick > u64::from(h) && chain(tick - u64::from(h), tick) {
        check_replays(tick, u64::from(h), post_now.expect("post"), &now, &mut checks);
    }
    let mut us = STATE.timing.us.get();
    us[1] = now_us() - part;
    STATE.timing.us.set(us);
    part = now_us();
    let mut held = STATE.records.held.get();
    held[ring_of(tick)].tick = tick;
    STATE.records.held.set(held);
    c_api::opred_held_latch(ring_of(tick) as u32);
    let from = tick.wrapping_sub(u64::from(h));
    if checks.have[KIND_REAL] && c_api::opred_base_ok(from) != 0 && h <= c_api::opred_horizon_max() {
        check_paths(from, h as usize, &now, &mut checks);
    }
    let slot = c_api::stats_slot();
    if usable || (slot != 0 && STATE.records.free.get()[ring_of(tick)].tick == tick) {
        if c_api::opred_checked_now() != 0 {
            let (p, a) = (c_api::opred_old_pos(), c_api::opred_old_ang());
            checks.have[KIND_NOW] = true;
            checks.err[KIND_NOW] = [p, a];
            score(KIND_NOW, p, a, false);
        }
        if c_api::opred_checked_now() != 0 && c_api::opred_last_shown_pos() >= 0.0 {
            let (p, a) = (c_api::opred_last_shown_pos(), c_api::opred_last_shown_ang());
            checks.have[KIND_SHOWN] = true;
            checks.err[KIND_SHOWN] = [p, a];
            score(KIND_SHOWN, p, a, false);
        }
    }
    let ended = now_us();
    let mut us = STATE.timing.us.get();
    us[2] = ended - part;
    us[3] = ended - started;
    STATE.timing.us.set(us);
    time_parts(usable);
    let c = controller();
    let parent = c_api::opred_parent();
    let moved = !STATE.parent.get().is_null() && !parent.is_null() && STATE.parent.get() != parent;
    STATE.parent.set(parent);
    write_frame(row, tick, h, post_now, d, moved, c, &checks);
}

/// The row's text (C's status calls of osolv_frame, in its order).
#[allow(clippy::too_many_arguments)]
fn write_frame(
    row: &mut Row,
    tick: u64,
    h: u32,
    post_now: Option<usize>,
    d: Option<usize>,
    moved: bool,
    c: x4::Address,
    checks: &Checks,
) {
    let raw_valid = c_api::opred_raw_valid() != 0;
    row.u64("tick", tick)
        .uint("h", h)
        .int("call", i32::from(post_now.is_some()))
        .int("zone", i32::from(moved))
        .uint("flight", if raw_valid { c_api::opred_raw_flight() } else { 2 })
        .uint("ap", if raw_valid { c_api::opred_raw_autopilot() } else { 2 })
        .uint("drive", drive(c));
    if row.fits() {
        let drew = if c_api::opred_solver_tick() != tick {
            0
        } else if STATE.records.free.get()[ring_of(tick)].tick == tick {
            2
        } else {
            1
        };
        row.int("drew", drew).key("corr");
        row.append_general(c_api::opred_correction_p(), 3).append_text("/");
        row.append_general(c_api::opred_correction_r(), 3);
    }
    if row.fits() {
        let delta = d.map(|d| deltas().with_mut(|dl| dl[d]));
        row.uint("put", delta.map_or(0, |d| d.count)).key("foreign");
        row.append_uint(delta.map_or(0, |d| d.foreign)).append_text("/");
        row.append_general(delta.map_or(0.0, |d| d.foreign_p), 3).append_text("/");
        row.append_general(delta.map_or(0.0, |d| d.foreign_v), 3).append_text("/");
        row.append_general(delta.map_or(0.0, |d| d.foreign_w), 3);
        row.int("exact", if checks.have[KIND_REAL] { i32::from(checks.exact) } else { -1 });
    }
    for k in 0..KINDS {
        if row.fits() {
            row.write_part(|rest| {
                pair(rest, KIND_NAMES[k], checks.have[k], checks.err[k][0], checks.err[k][1])
            });
        }
    }
    if let Some(p) = post_now {
        for i in 0..6u32 {
            if row.fits() {
                row.append_text(if i != 0 { "," } else { " wish=" });
                row.append_general(posts().with_mut(|s| wanted(&s[p], i)), 5);
            }
        }
        for i in 0..9u32 {
            if row.fits() {
                row.append_text(if i != 0 { "," } else { " limits=" });
                row.append_general(
                    posts().with_mut(|s| limit(&s[p], if i < 3 { i } else { i - 3 }, i < 3)),
                    5,
                );
            }
        }
    }
    if row.fits() {
        let us = STATE.timing.us.get();
        row.key("us").append_fixed(us[0], 0).append_text("/").append_fixed(us[1], 0).append_text("/");
        row.append_fixed(us[2], 0).append_text("/").append_fixed(us[3], 0);
    }
}

/// What X4 put in before its call of step `tick`, when armed and recorded (C's osolv_delta_text's first test).
pub fn delta_of(tick: u64) -> Option<usize> {
    if STATE.switches.armed.is_set() { between(tick) } else { None }
}

/// Everything X4 put in before its call of step tick (offline replays): index:word,... (C's osolv_delta_text).
pub fn delta_text(tick: u64, d: usize, row: &mut Row) {
    let delta = deltas().with_mut(|dl| dl[d]);
    row.u64("tick", tick).uint("n", delta.count).uint("foreign", delta.foreign).key("put");
    let mut i = 0;
    while i < delta.count as usize && row.fits() {
        row.append_text(if i != 0 { "," } else { "" });
        row.append_hex(u32::from(delta.index[i])).append_text(":").append_hex_u64(delta.value[i]);
        i += 1;
    }
}

/// The parts the state after X4's call is dumped in.
pub const DUMP_PARTS: u32 = (size_of::<SolverState>() / PART) as u32;

/// The state to dump for part `part` this step, and room for it (C's osolv_dump_text's first test).
pub fn dump_of(part: u32, capacity: usize) -> Option<usize> {
    let tick = c_api::stats_issued();
    let state = if STATE.switches.armed.is_set() && part < DUMP_PARTS { post(tick) } else { None };
    state.filter(|_| capacity >= PART * 2 + 128)
}

/// Byte `at` of a state, as C's memory holds it (little-endian).
fn state_byte(s: &SolverState, at: usize) -> u8 {
    let tail = at.wrapping_sub(BLOCK_BYTES);
    let word = if at < BLOCK_BYTES {
        s.words[at / 8]
    } else if tail < 32 {
        s.acceleration[tail / 8]
    } else {
        let floats = at - BLOCK_BYTES - 32; // local 8, pose 16, velocity 8 floats
        let f = floats / 4;
        let value = if f < 8 {
            s.local[f]
        } else if f < 24 {
            s.pose[f - 8]
        } else {
            s.velocity[f - 24]
        };
        return (value.to_bits() >> (8 * (floats % 4))) as u8;
    };
    (word >> (8 * (at % 8))) as u8
}

/// Part 0..49 (2048 bytes each) of the state after X4's call of this step, in hex (C's osolv_dump_text).
pub fn dump_text(part: u32, state: usize, row: &mut Row) {
    let tick = c_api::stats_issued();
    row.u64("tick", tick).uint("part", part);
    row.hex_u64("at", c_api::table_address(work()).value() as u64);
    row.hex_u64("image", c_api::image_base());
    row.key("bytes");
    let digits = b"0123456789abcdef";
    posts().with_mut(|p| {
        let start = part as usize * PART;
        for i in 0..PART {
            let b = state_byte(&p[state], start + i);
            row.append_char(digits[usize::from(b >> 4)]);
            row.append_char(digits[usize::from(b & 15)]);
        }
    });
}

/// The own_solver_status row (C's osolv_status).
pub fn status(row: &mut Row) {
    let s = &STATE.switches;
    let c = &STATE.counters;
    let t = &STATE.timing;
    row.int("armed", i32::from(s.armed.is_set()))
        .int("draws", i32::from(s.draws.is_set()))
        .int("checks", i32::from(s.checks.is_set()))
        .int("off", i32::from(s.off.is_set()))
        .u64("switches", c_api::opred_solver_switches())
        .int("installed", i32::from(s.installed.is_set()))
        .ctext("stage", STATE.stage.get())
        .u64("drawn", c.drawn.get())
        .u64("continued", c.continued.get())
        .u64("laid", c.laid.get())
        .u64("free", c.frees.get())
        .u64("apart", c.apart.get())
        .u64("pushed", c.pushes.get())
        .key("draw_us");
    let continued = c.continued.get();
    row.append_fixed(if continued != 0 { t.draw_sum.get() / continued as f64 } else { 0.0 }, 0);
    row.append_text("/").append_fixed(t.draw_max.get(), 0);
    row.u64("calls", c.calls.get())
        .u64("own", c.own.get())
        .u64("again", c.again.get())
        .u64("frames", c.frames.get());
    row.key("one").append_u64(c.one.get()).append_text("/").append_u64(c.one_exact.get()).append_text("/");
    row.append_u64(c.one_words.get());
    row.u64("skipped", c.one_skipped.get())
        .u64("foreign", c.foreigns.get())
        .u64("overflow", c.overflows.get())
        .u64("bad", c.bad.get())
        .key("us");
    let (n, sum, max) = (t.us_n.get(), t.us_sum.get(), t.us_max.get());
    for i in 0..4 {
        row.append_text(if i != 0 { "," } else { "" });
        row.append_fixed(if n != 0 { sum[i] / n as f64 } else { 0.0 }, 0);
        row.append_text("/").append_fixed(max[i], 0);
    }
    let stats = STATE.stats.get();
    for k in 0..KINDS {
        if row.fits() {
            let s = &stats[k];
            let m = if s.n != 0 { s.n as f64 } else { 1.0 };
            row.key(KIND_NAMES[k]).append_u64(s.n).append_text("/").append_u64(s.exact).append_text("/");
            row.append_general(s.sum_p / m, 4).append_text("/").append_general(s.max_p, 4).append_text("/");
            row.append_general(s.sum_a / m, 4).append_text("/").append_general(s.max_a, 4);
        }
    }
}
