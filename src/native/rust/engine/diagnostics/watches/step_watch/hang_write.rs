//! The crash note's hang lines: STEP_HANG with both stacks and the figures, STEP_HANG_END (lines.h).
use x4::data::app;
use x4::{Ordering, Row, image};

use super::c_api;
use super::figures_compute::{ms, plus};
use super::marks_set;
use super::state::STATE;
use super::types::{Figures, WALL_BYTES};

/// key=+N: a count's growth since the base sample (swatch_plus_field).
fn plus_field(row: &mut Row<'_>, key: &str, value: u64) {
    row.key(key);
    row.append_text("+");
    row.append_u64(value);
}

/// The hang line's figures: memory, faults, I/O and CPU, each since the base sample where it is +N
/// (swatch_text_figures).
fn figures_write(row: &mut Row<'_>, now: &Figures, base: &Figures) {
    let mb: u64 = 1024 * 1024;
    let kb: u64 = 1024;
    let ticks_per_ms: u64 = 10000; // the CPU times count 100 ns
    row.u64("ws_mb", now.ws / mb);
    row.u64("peak_mb", now.peak_ws / mb);
    row.u64("commit_mb", now.commit / mb);
    plus_field(row, "faults", plus(now.faults, base.faults));
    row.u64("avail_mb", now.avail_phys / mb);
    row.u64("load", now.load);
    plus_field(row, "io_read_kb", plus(now.io_read, base.io_read) / kb);
    plus_field(row, "io_write_kb", plus(now.io_write, base.io_write) / kb);
    plus_field(row, "io_other_kb", plus(now.io_other, base.io_other) / kb);
    plus_field(row, "io_ops", plus(now.io_reads, base.io_reads));
    row.append_text("/+");
    row.append_u64(plus(now.io_writes, base.io_writes));
    plus_field(row, "cpu_ms", plus(now.kernel, base.kernel) / ticks_per_ms);
    row.append_text("/+");
    row.append_u64(plus(now.user, base.user) / ticks_per_ms);
    plus_field(row, "main_cpu_ms", plus(now.main_cpu, base.main_cpu) / ticks_per_ms);
    plus_field(row, "frame_cpu_ms", plus(now.frame_cpu, base.frame_cpu) / ticks_per_ms);
    row.u64("base_ms", ms(base.at, now.at));
}

/// X4 is tearing its world down: the app state flags' teardown bit, read guarded (C: image && read_local(...)).
fn teardown_now() -> bool {
    c_api::image_present()
        && image::read_global::<u32>(&app::global::STATE_FLAGS)
            .is_some_and(|flags| flags & c_api::APP_TEARDOWN != 0)
}

/// The text of one STEP_HANG line into `row`: its length, 0 when the stacks find no room (swatch_text).
pub fn text(tick: u64, ms: u64, sample: u32, now: &Figures, base: &Figures, row: &mut Row<'_>) -> i32 {
    let mut at = [0u8; WALL_BYTES];
    c_api::wall_write(&mut at);
    let teardown = teardown_now();
    let held = c_api::traffic_held();
    row.word("[X4LAN]");
    row.word("NATIVE_GATE");
    row.word("STEP_HANG");
    row.u64("tick", tick);
    row.u64("ms", ms);
    row.uint("sample", sample);
    row.chars("at", &at);
    row.text("where", marks_set::name(STATE.marks.at.load(Ordering::SeqCst)));
    row.int("loading", STATE.marks.loading.load(Ordering::SeqCst));
    row.int("teardown", i32::from(teardown));
    row.uint("held", held);
    figures_write(row, now, base);
    row.key("main");
    if !row.has_room(16) {
        return 0;
    }
    // the main thread's stack in half the room left, the frame thread's in the rest
    row.write_part(|rest| {
        let half = rest.len() / 2;
        c_api::stack_write(0, &mut rest[..half])
    });
    row.key("frame");
    if !row.has_room(8) {
        return 0;
    }
    row.write_part(|rest| {
        let room = rest.len() - 4;
        c_api::stack_write(1, &mut rest[..room])
    });
    row.append_text("\r\n");
    row.length()
}

/// One line into the crash note, counted; nothing for a length of 0 or less (swatch_write).
pub fn write(text: &[u8], length: i32) {
    if length <= 0 {
        return;
    }
    c_api::crash_note_write(text, length);
    STATE.counts.lines.fetch_add(1, Ordering::SeqCst);
}

/// End the open hang: a STEP_HANG_END line when it has samples, then nothing is open (swatch_close).
pub fn close(ended: &str) {
    let stretch = &STATE.stretch;
    if stretch.open_samples.get() != 0 {
        let mut at = [0u8; WALL_BYTES];
        c_api::wall_write(&mut at);
        STATE.buffers.line.with_mut(|line| {
            let mut row = Row::begin(line);
            row.append_text("[X4LAN] NATIVE_GATE STEP_HANG_END tick=");
            row.append_u64(stretch.open_tick.get());
            row.append_text(" ms=");
            row.append_u64(stretch.open_ms.get());
            row.append_text(" samples=");
            row.append_uint(stretch.open_samples.get());
            row.append_text(" at=");
            row.append_chars(&at);
            row.append_text(" ended=");
            row.append_text(ended);
            row.append_text("\r\n");
            let n = row.length();
            if n > 0 && (n as usize) < line.len() {
                write(line, n);
            }
        });
    }
    stretch.open.set(0);
    stretch.open_samples.set(0);
    stretch.have_base.set(0);
}
