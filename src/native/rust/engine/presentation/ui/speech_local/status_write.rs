//! The SPEECH_LOCAL row: the answer and its counters, the owned frames, the line hooks and their counts.
use core::sync::atomic::{AtomicI64, Ordering};

use x4::Row;

use super::c_api;
use super::state::STATE;

/// An atomic counter's value.
fn count(counter: &AtomicI64) -> i64 {
    counter.load(Ordering::SeqCst)
}

/// The fields armed= to subtitles= (C: spl_status_armed).
fn armed_part(row: &mut Row) {
    let answer = &STATE.answer;
    let lines = &STATE.lines;
    row.int("armed", answer.armed.get());
    row.int("muted", answer.muted.get());
    row.hex_digits("site", c_api::mute_site(), 4);
    row.u64("frames", answer.frames.get());
    row.u64("toggles", answer.toggles.get());
    row.u64("catchup", answer.catchup.get());
    row.u64("far", answer.far.get());
    row.u64("near", answer.near.get());
    row.u64("unknown", answer.unknown.get());
    row.ctext("stage", answer.stage.get());
    row.key("owned");
    row.append_u64(answer.owner_frames.get());
    row.append_text("/");
    row.append_u64(answer.owner_played.get());
    row.append_text("/");
    row.append_u64(answer.owner_muted.get());
    row.key("lines");
    row.append_int(lines.installed.get());
    row.append_text("/");
    row.append_i64(count(&lines.lines_noted));
    row.append_text("/");
    row.append_i64(count(&lines.lines_played));
    row.append_text("/");
    row.append_i64(count(&lines.lines_muted));
    row.key("cues");
    row.append_int(lines.queue_installed.get());
    row.append_text("/");
    row.append_i64(count(&lines.cues_noted));
    row.append_text("/");
    row.append_i64(count(&lines.cues_cleared));
    row.key("subtitles");
    row.append_int(STATE.subtitles.pick_installed.get());
    row.append_text("/");
    row.append_i64(count(&STATE.subtitles.pick_hidden));
}

/// SPEECH_LOCAL's fields (input_feedback's part follows in the Lua method) (C: spl_status).
pub fn status(row: &mut Row) {
    let cuts = &STATE.cuts;
    armed_part(row);
    row.key("cut");
    row.append_int(cuts.cut_installed.get());
    row.append_text("/");
    row.append_i64(count(&cuts.cut_calls));
    row.append_text("/");
    row.append_i64(count(&cuts.cut_ended));
    row.append_text("/");
    row.append_i64(count(&cuts.cut_none));
    row.append_text("/");
    row.append_i64(count(&cuts.cut_plain));
    row.key("finish");
    row.append_int(cuts.finish_installed.get());
    row.append_text("/");
    row.append_i64(count(&cuts.finish_calls));
    row.i64("durs", count(&cuts.duration_changes));
    row.key("first");
    row.append_int(cuts.first_installed.get());
    row.append_text("/");
    row.append_i64(count(&cuts.first_same));
    row.append_text("/");
    row.append_i64(count(&cuts.first_other));
    row.append_text("/");
    row.append_i64(count(&cuts.first_plain));
    row.int("lazy", STATE.answer.lazy.get());
    row.int("site_muted", STATE.answer.site_muted.get());
    row.u64("flips", STATE.answer.flips.get());
    row.i64("convs", count(&STATE.lines.convs_noted));
    row.int("readout", i32::from(STATE.lines.readout_off.get() == 0));
    row.append_text("/");
    row.append_i64(count(&STATE.lines.readout_asked));
    row.append_text("/");
    row.append_i64(count(&STATE.lines.readout_off_count));
    row.i64("voices", count(&STATE.lines.voices_noted));
}
