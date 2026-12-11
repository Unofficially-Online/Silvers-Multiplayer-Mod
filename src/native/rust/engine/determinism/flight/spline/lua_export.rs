//! Lua: gate.spline_join_all (the arming before the first admitted frame) and gate.spline, a fixture ship's
//! last spline update as the SPLINE row (C's lua/spline_lua.h). The probe calls them on the UI thread.
use x4::lua::Lua;
use x4::{Row, float, gate};

use super::c_api;
use super::hook_install::join_all_arm;
use super::state::STATE;
use super::types::{AFTER, BEFORE, Sample};

/// Bytes of the row buffer (C's char out[8192]).
const ROW_BYTES: usize = 8192;

/// gate.spline_join_all(): 1 armed.
pub fn spline_join_all(lua: &mut Lua) -> i32 {
    lua.push_flag(join_all_arm());
    1
}

/// One pending half as `count:status:flags`.
fn pending_status(row: &mut Row, key: &str, sample: &Sample, half: usize) {
    row.key(key)
        .append_u64(sample.pending_count.at(half))
        .append_text(":")
        .append_hex_digits(sample.pending_status.at(half), 8)
        .append_text(":")
        .append_hex_digits(sample.pending_flags.at(half), 8);
}

/// A block of words, each as eight hex digits.
fn words_status(row: &mut Row, key: &str, words: &[u32]) {
    row.key(key);
    for &word in words {
        row.append_hex_digits(word, 8);
    }
}

/// The SPLINE row of `sample`.
fn sample_status(row: &mut Row, sample: &Sample) {
    row.u64("tick", sample.tick.get())
        .u64("calls", sample.calls.get())
        .u64("cheap", sample.cheap.get())
        .u64("applied_cheap", sample.applied_cheap.get())
        .u64("player", sample.player.get())
        .hex_digits("dt", sample.dt.get(), 8)
        .hex64("time", sample.time.get())
        .u64("waited", sample.waited.get());
    pending_status(row, "pending_before", sample, BEFORE);
    pending_status(row, "pending_after", sample, AFTER);
    let model = sample.model.get();
    let slot = sample.slot.get();
    words_status(row, "model_before", &model[BEFORE]);
    words_status(row, "model_after", &model[AFTER]);
    words_status(row, "before", &slot[BEFORE]);
    words_status(row, "after", &slot[AFTER]);
    words_status(row, "params", &sample.params.get());
}

/// gate.spline(actor): fixture ship actor's last spline update; nil when never installed, off the UI thread
/// or not a ship actor. The last sample stays readable after the restore, so the failed tick shows.
pub fn spline(lua: &mut Lua) -> i32 {
    let actor = lua.number(1);
    if (!STATE.installed.is_set() && !STATE.restored.is_set())
        || !gate::on_frame_thread()
        || !actor.is_finite()
        || c_api::actor_number_is_ship(actor) == 0
    {
        lua.push_nil();
        return 1;
    }
    let sample = &STATE.samples[float::to_u32_c(actor) as usize - 1];
    let mut out = [0u8; ROW_BYTES];
    let length = {
        let mut row = Row::begin(&mut out);
        sample_status(&mut row, sample);
        row.length()
    };
    // C pushes status_length bytes; the row never reaches the buffer's size (about 7.5k of 8192).
    let length = usize::try_from(length).unwrap_or(0).min(out.len());
    lua.push_text(&out[..length]);
    1
}
