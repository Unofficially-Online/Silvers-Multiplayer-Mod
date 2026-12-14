//! The RENDER_MIDSTEP and RENDER_PRESENT rows, written as C's status calls wrote them (C's rmid_status and its two
//! field helpers split by the 64-field rule, rmid_present_status).
use x4::float::to_i64_c;
use x4::{Ordering, Row};

use super::c_api;
use super::fits_check::percentile;
use super::presents_note::phases;
use super::state::STATE;

/// rmid_status's fields draws= to s_last_x1000= (C's rmid_status_draws).
fn status_draws(row: &mut Row<'_>) {
    row.u64("draws", STATE.draws.get());
    row.u64("flips", STATE.flips.get());
    row.u64("cancels", STATE.cancels.get());
    row.key("skips");
    row.append_text("ready:").append_u64(STATE.skip_ready.get());
    row.append_text("/join:").append_u64(STATE.skip_join.get());
    row.append_text("/busy:").append_u64(STATE.skip_busy.get());
    row.append_text("/streamline:").append_u64(STATE.skip_streamline.get());
    row.append_text("/throttle:").append_u64(STATE.skip_throttle.get());
    row.append_text("/gfx:").append_u64(STATE.skip_gfx.get());
    row.append_text("/late:").append_u64(STATE.skip_late.get());
    row.i64("s_last_x1000", to_i64_c(STATE.s_last.get() * 1000.0));
}

/// rmid_status's fields park_max_us= to busy_notes= (C's rmid_status_park_max_us).
fn status_park(row: &mut Row<'_>) {
    let flips = STATE.flips.get();
    let draws = STATE.draws.get();
    row.u64("park_max_us", STATE.park_max_us.get());
    row.u64("flip_us", STATE.flip_us.get());
    row.u64("flip_mean_us", if flips != 0 { STATE.flip_sum_us.get() / flips } else { 0 });
    row.u64("draw_us", STATE.draw_us.get());
    row.u64("draw_mean_us", if draws != 0 { STATE.draw_sum_us.get() / draws } else { 0 });
    row.u64("draw_late", STATE.draw_late.get());
    row.u64("draw_late_max_us", STATE.draw_late_us_max.get());
    row.u64("early_done", STATE.early_done.get());
    row.uint("cameras", STATE.cameras.get());
    row.u64("waits", STATE.waits.get());
    row.u64("ready", STATE.wait_ready.get());
    row.u64("done", STATE.wait_done.get());
    row.u64("timeouts", STATE.wait_timeout.get());
    row.u64("foreign", STATE.wait_foreign.get());
    row.key("sl");
    for i in 0..4 {
        row.append_uint(u32::from(STATE.sl_bytes.at(i) != 0));
    }
    row.u64("tokens", STATE.tokens.get());
    row.u64("token_errors", STATE.token_errors.get());
    row.int("failures", STATE.failures.load(Ordering::SeqCst));
    row.int("restored", STATE.restored.get());
    row.u64("budget_skips", STATE.skip_budget.get());
    row.u64("behind_skips", STATE.skip_behind.get());
    row.u64("busy_us", STATE.busy_us.load(Ordering::SeqCst) as u64);
    row.u64("busy_mean_us", c_api::busy_mean_us() as u64);
    row.u64("predict_us", STATE.predict_us.get());
    row.u64("busy_notes", STATE.busy_notes.get());
}

/// C's rmid_status: "armed= installed= stage= why= skip= steps= frames= draws= ... period_ph_us=a/b".
pub fn status(row: &mut Row<'_>) {
    let frames = if STATE.frames.get() != 0 { STATE.frames.get() } else { 1 };
    row.int("armed", STATE.armed.get());
    row.int("installed", c_api::installed());
    row.ctext("stage", STATE.stage.get());
    row.ctext("why", STATE.why.get());
    row.ctext("skip", STATE.skip.get());
    row.u64("steps", STATE.steps.get());
    row.u64("frames", STATE.frames.get());
    status_draws(row);
    row.i64("s_mean_x1000", to_i64_c(STATE.s_sum.get() * 1000.0 / frames as f64));
    row.u64("mw_us", STATE.mw_us.get());
    row.u64("mw_mean_us", STATE.mw_sum_us.get() / frames);
    row.u64("mw_max_us", STATE.mw_max_us.get());
    row.u64("slot10_us", STATE.slot10_us.get());
    row.u64("slot10_mean_us", STATE.slot10_sum_us.get() / frames);
    row.u64("park_us", STATE.park_us.get());
    row.u64("park_mean_us", STATE.park_sum_us.get() / frames);
    status_park(row);
    // C reads the mean twice (two interlocked reads): the test and the division
    row.u64(
        "rate_x100",
        if c_api::window_mean_us() > 0 { 100_000_000u64 / c_api::window_mean_us() as u64 } else { 0 },
    );
    row.uint("window_n", STATE.window_n.get());
    row.u64("slack_frames", STATE.slack_frames.get());
    row.u64("behind_frames", STATE.behind_frames.get());
    row.u64("due_gap", STATE.due_gap.get());
    row.u64("anchor_gap", STATE.anchor_gap.get());
    row.u64("unit_us", c_api::rf_us(c_api::unit()));
    row.u64("front_frames", STATE.front_frames.get());
    row.key("deferred");
    row.append_u64(STATE.deferred_draws.get()).append_text("/").append_u64(STATE.deferred_forced.get());
    row.uint("phases", phases());
    row.key("period_ph_us");
    row.append_u64(c_api::rf_us(c_api::period_ph(0)))
        .append_text("/")
        .append_u64(c_api::rf_us(c_api::period_ph(1)));
}

/// C's rmid_present_status: since the start and since the last call (win_); the window resets. Under the lock.
pub fn present_status(row: &mut Row<'_>) {
    STATE.present_lock.with_exclusive(|| {
        let steps = if c_api::rf_steps() != 0 {
            c_api::rf_steps()
        } else {
            STATE.step_period_n.get().wrapping_add(1)
        };
        let presents = STATE.presents.load();
        let interval_n = STATE.interval_n.get();
        let win_n = STATE.interval_win_n.get();
        let win_steps = STATE.win_steps.get();
        row.u64("steps", steps);
        row.key("presents");
        row.append_u64(presents[0])
            .append_text("/")
            .append_u64(presents[1])
            .append_text("/")
            .append_u64(presents[2]);
        let all = presents[0].wrapping_add(presents[1]).wrapping_add(presents[2]);
        row.u64("per_step_x100", if steps != 0 { all.wrapping_mul(100) / steps } else { 0 });
        row.u64("p50_us", percentile(|i| STATE.hist.at(i), interval_n, 500));
        row.u64("p90_us", percentile(|i| STATE.hist.at(i), interval_n, 900));
        row.u64("p99_us", percentile(|i| STATE.hist.at(i), interval_n, 990));
        row.u64("max_us", STATE.interval_max_us.get());
        row.u64("mean_us", if interval_n != 0 { STATE.interval_sum_us.get() / interval_n } else { 0 });
        row.u64("win_n", win_n);
        row.u64(
            "win_per_step_x100",
            if win_steps != 0 { STATE.win_frames.get().wrapping_mul(100) / win_steps } else { 0 },
        );
        row.u64("win_p50_us", percentile(|i| STATE.hist_win.at(i), win_n, 500));
        row.u64("win_p90_us", percentile(|i| STATE.hist_win.at(i), win_n, 900));
        row.u64("win_p99_us", percentile(|i| STATE.hist_win.at(i), win_n, 990));
        row.u64("win_max_us", STATE.interval_win_max_us.get());
        row.u64("win_mean_us", if win_n != 0 { STATE.interval_win_sum_us.get() / win_n } else { 0 });
        let period_n = STATE.step_period_n.get();
        row.u64("step_mean_us", if period_n != 0 { STATE.step_period_sum_us.get() / period_n } else { 0 });
        row.u64("step_max_us", STATE.step_period_max_us.get());
        STATE.hist_win.fill(0);
        STATE.interval_win_n.set(0);
        STATE.interval_win_sum_us.set(0);
        STATE.interval_win_max_us.set(0);
        STATE.win_steps.set(0);
        STATE.win_frames.set(0);
    });
}
