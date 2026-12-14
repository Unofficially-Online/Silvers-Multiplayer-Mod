//! The HUD_BOXES row: the arm, why and the error, the state's life, the frames, the moves, the jitter, the links,
//! X4's scene updates and the measured gaps.
use x4::Row;

use super::state::STATE;

/// A mean of `sum` over `n`, 0 for none.
fn mean(sum: f64, n: u64) -> f64 {
    if n == 0 { 0.0 } else { sum / n as f64 }
}

/// armed= off= why= error=, the state's life, frames and calls, moves, jitter=n/rms/max, links=up/down/back,
/// commits and commit_us=mean/max, no_scene=, blocks=, gap=n/mean/max/big, drawn=n/mean/max (C: hbox_status).
pub fn status(row: &mut Row) {
    row.int("armed", STATE.armed.raw());
    row.int("off", STATE.off.raw());
    row.ctext("why", STATE.why.get());
    let error = STATE.error.get().map(|byte| byte as u8);
    let length = error.iter().position(|byte| *byte == 0).unwrap_or(error.len());
    if length == 0 {
        row.text("error", "-");
    } else {
        row.chars("error", &error[..length]);
    }
    row.u64("injected", STATE.injected.get());
    row.u64("closed", STATE.closed.get());
    row.u64("gone", STATE.gone.get());
    row.u64("notes", STATE.notes.get());
    row.u64("seen", STATE.seen_tick.get());
    row.u64("frames", STATE.frames.get());
    row.u64("calls", STATE.calls.get());
    row.u64("thread", STATE.thread.get());
    row.u64("stale", STATE.stale.get());
    row.u64("unheld", STATE.unheld.get());
    row.u64("moved", STATE.moved.get());
    row.general("move_mean", mean(STATE.sum.get(), STATE.moved.get()), 3);
    row.general("move_max", STATE.max.get(), 3);
    row.general("move_last_max", STATE.last_max.get(), 3);
    row.u64("big", STATE.moves_big.get());
    let jitter_n = STATE.jitter_n.get();
    let rms = if jitter_n == 0 { 0.0 } else { x4::math::sqrt(STATE.jitter_sq.get() / jitter_n as f64) };
    row.key("jitter").append_u64(jitter_n).append_text("/").append_general(rms, 3);
    row.append_text("/").append_general(STATE.jitter_max.get(), 3);
    row.key("links").append_u64(STATE.links_up.get()).append_text("/").append_u64(STATE.links_down.get());
    row.append_text("/").append_u64(STATE.links_back.get());
    row.u64("commits", STATE.commits.get());
    let commits = STATE.commits.get();
    let commit_mean = if commits == 0 { 0 } else { STATE.commit_us_sum.get() / commits };
    row.key("commit_us").append_u64(commit_mean).append_text("/").append_u64(STATE.commit_us_max.get());
    row.u64("no_scene", STATE.no_scene.get());
    row.u64("blocks", STATE.blocks_n.get());
    let gap_n = STATE.gap_n.get();
    row.key("gap").append_u64(gap_n).append_text("/").append_general(mean(STATE.gap_sum.get(), gap_n), 3);
    row.append_text("/")
        .append_general(STATE.gap_max.get(), 3)
        .append_text("/")
        .append_u64(STATE.gap_big.get());
    let drawn_n = STATE.drawn_n.get();
    row.key("drawn")
        .append_u64(drawn_n)
        .append_text("/")
        .append_general(mean(STATE.drawn_sum.get(), drawn_n), 3);
    row.append_text("/").append_general(STATE.drawn_max.get(), 3);
}
