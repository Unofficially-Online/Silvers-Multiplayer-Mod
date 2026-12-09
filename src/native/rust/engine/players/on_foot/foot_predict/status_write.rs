//! The status row and the per-step rows (C's foot_predict/arming.h, second part), call for call as C's builder.
use x4::Row;
use x4::math::exp;

use super::model_compute::{fit_gain, mouse_gain, response};
use super::mouse_read::raw_sign;
use super::state::{ARMED, STATE};
use super::steps_latch::own;
use super::types::{Mode, PILOT_SLOTS, ROWS, Slot, WALLS, reset};

/// The row to show for a cursor (the oldest kept when it fell out of the ring); None when there is none yet.
pub fn row_seq_shown(seq: u64) -> Option<u64> {
    let next = STATE.row_seq.get();
    if seq >= next {
        return None;
    }
    Some(if next - seq > ROWS as u64 { next - ROWS as u64 } else { seq })
}

/// FOOT_PREDICT_ROW of row `seq` (from row_seq_shown); its next cursor into `next`.
pub fn row_text(row: &mut Row, seq: u64, next: &mut u64) {
    let r = STATE.ring.at((seq % ROWS as u64) as usize);
    row.u64("seq", r.seq);
    row.u64("tick", r.tick);
    row.uint("lag", r.lag);
    row.uint("h", r.h);
    row.uint("got", r.got);
    row.fixed("lead", r.lead, 2);
    row.uint("ready", r.ready);
    row.key("keys");
    row.append_text("0x");
    row.append_hex_digits(r.keys, 3);
    row.fixed("speed", r.speed, 3);
    row.fixed("corr_mm", r.corr_m * 1000.0, 1);
    row.fixed("corr_mrad", r.corr_rad * 1000.0, 2);
    row.fixed("err_mm", r.err_m * 1000.0, 1);
    row.fixed("err_mrad", r.err_rad * 1000.0, 2);
    row.fixed("now_mm", r.now_m * 1000.0, 1);
    row.fixed("now_mrad", r.now_rad * 1000.0, 2);
    row.fixed("yaw_rate", r.yaw_rate, 3);
    row.uint("guard", r.guard);
    *next = seq + 1;
}

/// The fields samples= to guards=.
fn samples_write(row: &mut Row) {
    row.u64("samples", STATE.samples.get());
    row.u64("steps", STATE.steps.get());
    row.u64("predictions", STATE.predictions.get());
    row.u64("short", STATE.short.get());
    row.u64("checked", STATE.checked.get());
    row.u64("frames", STATE.frames.get());
    row.u64("drawn", STATE.drawn.get());
    row.key("resets");
    for i in 0..reset::RESETS {
        if i != 0 {
            row.append_text(",");
        }
        row.append_text(reset::NAMES[i]);
        row.append_text(":");
        row.append_u64(STATE.resets.at(i));
    }
    row.u64("snaps", STATE.snaps.get());
    row.u64("eased", STATE.eased.get());
    row.key("guards");
    row.append_text("seat:");
    row.append_u64(STATE.guards.at(0));
    row.append_text(",stuck:");
    row.append_u64(STATE.guards.at(1));
    row.append_text(",pushed:");
    row.append_u64(STATE.guards.at(2));
}

/// The fields raw= to judged= (after live's own value).
fn raw_write(row: &mut Row) {
    row.append_text("/");
    row.append_int(raw_sign(0));
    row.append_text(",");
    row.append_int(raw_sign(1));
    row.append_text("/");
    row.append_u64(STATE.live_frames.get());
    row.int("raw", STATE.raw_ok.raw());
    row.key("sens");
    row.append_general(STATE.sens.at(0) as f64, 3);
    row.append_text(",");
    row.append_general(STATE.sens.at(1) as f64, 3);
    row.key("judged");
    for axis in 0..2 {
        if axis != 0 {
            row.append_text(",");
        }
        row.append_fixed(STATE.raw_yes.at(axis), 1);
        row.append_text("/");
        row.append_fixed(STATE.raw_against.at(axis), 1);
        row.append_text("/");
        row.append_fixed(STATE.raw_none.at(axis), 1);
    }
}

/// Three ticks of a response table and its first tick's samples.
fn table_write(row: &mut Row, key: &str, table: &[f64], count: f64) {
    row.key(key);
    row.append_general(table[0], 3);
    row.append_text(",");
    row.append_general(table[3], 3);
    row.append_text(",");
    row.append_general(table[8], 3);
    row.append_text("/");
    row.append_fixed(count, 0);
}

/// The own slot's turn models, mouse and rate gains, and its speeds by movement.
fn turns_write(row: &mut Row, p: &Slot) {
    table_write(row, "turn_on", &p.turn_on[0], p.turn_on_n[0][0]);
    table_write(row, "turn_off", &p.turn_off[0], p.turn_off_n[0][0]);
    row.key("mouse");
    row.append_general(mouse_gain(p, 0), 5);
    row.append_text(",");
    row.append_general(mouse_gain(p, 1), 5);
    row.key("rate");
    row.append_general(fit_gain(&p.rate[0]), 4);
    row.append_text(",");
    row.append_general(fit_gain(&p.rate[1]), 4);
    row.key("rate_acc");
    row.append_general(p.rate_acc[0], 4);
    row.append_text(",");
    row.append_general(p.rate_acc[1], 4);
    row.key("speed");
    row.append_fixed(exp(p.theta[0]), 3);
    row.append_text(",");
    row.append_fixed(exp(p.theta[1]), 3);
    row.append_text(",");
    row.append_fixed(exp(p.theta[2]), 3);
    row.fixed("run", exp(p.theta[3]), 3);
    row.fixed("slow", exp(p.theta[4]), 3);
    row.fixed("crouch", exp(p.theta[5]), 3);
    row.fixed("both", exp(p.theta[6]), 3);
}

/// The fits used per speed, the signs, the response, the walls and the pitch limit.
fn fits_write(row: &mut Row, p: &Slot, walls: u32) {
    row.key("fits");
    for i in 0..p.used.len() {
        if i != 0 {
            row.append_text(",");
        }
        row.append_uint(p.used[i]);
    }
    row.key("sign");
    row.format_f64(c"%+.0f", p.sign[0]); // the sign always: no typed appender writes it
    row.append_text(",");
    row.format_f64(c"%+.0f", p.sign[1]);
    row.fixed("acc_k", response(), 3);
    row.key("walls");
    row.append_uint(walls);
    row.append_text("/");
    row.append_u64(STATE.walls_met.get());
    row.int("small", p.small);
    row.fixed("pitch_max", p.pitch_max, 3);
}

/// The prediction and correction errors and the latencies; c, k, ld, ls: the counts they are averaged over.
fn errors_write(row: &mut Row, p: &Slot, c: f64, k: f64, ld: f64, ls: f64) {
    row.key("err_m");
    row.append_fixed(p.err_p.model, 4);
    row.append_text("/");
    row.append_fixed(p.err_p.hold, 4);
    row.key("err_rad");
    row.append_fixed(p.err_a.model, 5);
    row.append_text("/");
    row.append_fixed(p.err_a.hold, 5);
    row.fixed("err_n", p.err_p.n, 0);
    row.key("model_m");
    row.append_fixed(STATE.err_m_sum.get() / k, 4);
    row.append_text("/");
    row.append_fixed(STATE.err_m_max.get(), 4);
    row.key("model_rad");
    row.append_fixed(STATE.err_rad_sum.get() / k, 5);
    row.append_text("/");
    row.append_fixed(STATE.err_rad_max.get(), 5);
    row.key("corr_m");
    row.append_fixed(STATE.corr_m_sum.get() / c, 4);
    row.append_text("/");
    row.append_fixed(STATE.corr_m_max.get(), 4);
    row.key("corr_rad");
    row.append_fixed(STATE.corr_rad_sum.get() / c, 5);
    row.append_text("/");
    row.append_fixed(STATE.corr_rad_max.get(), 5);
    row.u64("corr_n", STATE.corr_n.get());
    row.fixed("lat_disp_ms", STATE.lat_ms.at(0) / ld, 1);
    row.fixed("lat_disp_ticks", STATE.lat_ticks.at(0) / ld, 2);
    row.fixed("lat_sim_ms", STATE.lat_ms.at(1) / ls, 1);
    row.fixed("lat_sim_ticks", STATE.lat_ticks.at(1) / ls, 2);
    row.key("lat_n");
    row.append_u64(STATE.lat_n.at(0));
    row.append_text("/");
    row.append_u64(STATE.lat_n.at(1));
    row.u64("lat_timeouts", STATE.lat_timeouts.get());
    row.key("live");
    row.append_int(p.live);
}

/// foot_predict_status: mode, stage, the own slot's model and display, the counters.
pub fn status(row: &mut Row) {
    let slot = own();
    let index = if slot >= 1 && slot as usize <= PILOT_SLOTS { slot as usize } else { 0 };
    STATE.slots.with_mut(|slots| status_of(row, slot, &slots[index]));
}

/// The status row over the shown slot `p`.
fn status_of(row: &mut Row, slot: u32, p: &Slot) {
    let corr_n = STATE.corr_n.get();
    let checked = STATE.checked.get();
    let c = if corr_n != 0 { corr_n as f64 } else { 1.0 };
    let k = if checked != 0 { checked as f64 } else { 1.0 };
    let mut walls = 0u32;
    for i in 0..WALLS {
        if !p.walls[i].room.is_null() {
            walls += 1;
        }
    }
    let lat_n = STATE.lat_n.get();
    let ld = if lat_n[0] != 0 { lat_n[0] as f64 } else { 1.0 };
    let ls = if lat_n[1] != 0 { lat_n[1] as f64 } else { 1.0 };
    let mode = STATE.mode.get();
    row.text(
        "mode",
        if mode == Mode::PRESENT {
            "present"
        } else if mode == Mode::OBSERVE {
            "observe"
        } else {
            "off"
        },
    );
    row.int("armed", ARMED.raw());
    row.ctext("stage", STATE.stage.get());
    row.uint("slot", slot);
    row.u64("tick", STATE.last_tick.get());
    row.uint("lag", p.lag);
    row.uint("h", p.h);
    row.fixed("lead", p.lead, 2);
    row.key("ready");
    row.append_text(if p.ready_p != 0 { "p" } else { "-" });
    row.append_text(if p.ready_a != 0 { "a" } else { "-" });
    samples_write(row);
    row.uint("guard", p.guard);
    row.u64("lag_switches", STATE.lag_switches.get());
    row.u64("bank_starts", STATE.bank_starts.get());
    row.u64("norecord", STATE.norecord.get());
    turns_write(row, p);
    fits_write(row, p, walls);
    errors_write(row, p, c, k, ld, ls);
    raw_write(row);
}
