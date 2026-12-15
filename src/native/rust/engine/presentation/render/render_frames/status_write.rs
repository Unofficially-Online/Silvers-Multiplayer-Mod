//! The RENDER_FRAMES row and the frame split, written as C's status calls wrote them (C's rf_status, rf_split).
use x4::{Ordering, Row};

use super::c_api;
use super::clock_read::us;
use super::state::STATE;
use super::types::Pacing;

/// "fps= eff_fps= x4_limit= pacing= refresh= focused= background= ready= missing= stage= why= steps= rframes=
/// per_step_x100= hist=a/b/c/d/e last_gap= ... pass_live=".
pub fn status(row: &mut Row<'_>) {
    let steps = STATE.steps.get();
    let frames = STATE.frames.get();
    let total = steps.wrapping_add(frames);
    row.uint("fps", STATE.fps.get());
    row.uint("eff_fps", STATE.eff_fps.get());
    row.uint("x4_limit", STATE.x4_limit.get());
    let pacing = STATE.pacing.get();
    row.text(
        "pacing",
        if pacing == Pacing::CLASSIC {
            "classic"
        } else if pacing == Pacing::FRAMES {
            "frames"
        } else if pacing == Pacing::FRONT {
            "front"
        } else {
            "even"
        },
    );
    row.uint("refresh", STATE.refresh.get());
    row.uint("focused", STATE.focused.get());
    row.uint("background", STATE.background_fps.get());
    row.int("ready", i32::from(STATE.missing.get().is(c"-")));
    row.ctext("missing", STATE.missing.get());
    row.ctext("stage", STATE.stage.get());
    row.ctext("why", STATE.why.get());
    row.u64("steps", steps);
    row.u64("rframes", frames);
    row.u64("per_step_x100", if steps != 0 { total.wrapping_mul(100) / steps } else { 0 });
    row.key("hist");
    let hist = STATE.hist.get();
    for (i, count) in hist.iter().enumerate() {
        if i > 0 {
            row.append_text("/");
        }
        row.append_u64(*count);
    }
    row.u64("last_gap", STATE.last_gap.get());
    row.u64("max_gap", STATE.max_gap.get());
    row.u64("period_us", STATE.period_us.get());
    row.u64("mean_period_us", if frames != 0 { STATE.period_sum_us.get() / frames } else { 0 });
    row.u64("max_period_us", STATE.period_max_us.get());
    row.u64("main_us", STATE.main_us.get());
    row.u64("mw_us", STATE.mw_us.get());
    row.u64("mw_frames", STATE.mw_frames.get());
    row.u64("slot10_r_us", STATE.slot10_r_us.get());
    row.u64("slot10_step_us", STATE.slot10_step_us.get());
    row.u64("est_us", us(STATE.estimate.get()));
    row.u64("interval_us", us(STATE.interval.get()));
    row.u64("late", STATE.late.get());
    row.u64("late_us_max", STATE.late_us_max.get());
    row.u64("not_ready", STATE.not_ready.get());
    row.u64("holds", STATE.holds.get());
    row.uint("masked", STATE.masked_count.get());
    row.i64("failures", STATE.failures.load(Ordering::SeqCst));
    row.int("restored", STATE.restored.get());
    row.u64("pass_live", STATE.pass_live.get());
    row.key("tls");
    row.append_u64(STATE.tls_steps.get());
    row.append_text("/");
    row.append_u64(STATE.tls_fixed.get());
}

/// The last step's MoveWorker frame (sim_us) split into slot 10 and the rest, plus the render-only frames of the
/// gap before the current step: "slot10_us= sim_rest_us= rframes= rframe_us=".
pub fn split(row: &mut Row<'_>) {
    let slot10 = STATE.slot10_step_us.get();
    let rest = (c_api::sim_us() as i64).wrapping_sub(slot10 as i64);
    row.u64("slot10_us", slot10);
    row.i64("sim_rest_us", rest);
    row.u64("rframes", STATE.last_gap.get());
    row.u64("rframe_us", STATE.period_us.get());
}
