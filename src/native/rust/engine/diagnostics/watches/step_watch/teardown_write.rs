//! After a world teardown (X4's Exit to main menu, seen by the crash note): one TEARDOWN_SAMPLE line per poll with
//! the main and the UI thread's stacks, whether the gate still runs or not, up to TEARDOWN_SAMPLES (lines.h).
use x4::{Row, os};

use super::c_api;
use super::figures_compute::ms;
use super::hang_write;
use super::state::STATE;
use super::types::{TEARDOWN_SAMPLES, WALL_BYTES};

/// One TEARDOWN_SAMPLE line when a teardown was seen and the crash note is armed (swatch_teardown_poll).
pub fn poll() {
    let teardown = &STATE.teardown;
    let now = os::performance_counter();
    if teardown.since.get() == 0 {
        if !c_api::crash_note_teardown_seen() {
            return;
        }
        teardown.since.set(now);
    }
    if teardown.samples.get() >= TEARDOWN_SAMPLES || !c_api::crash_note_armed() {
        return;
    }
    c_api::follow_watched(0, c_api::main_thread());
    c_api::follow_watched(1, c_api::ui_thread());
    teardown.stacks.with_mut(|stacks| {
        c_api::stack_write(0, &mut stacks[0]);
        c_api::stack_write(1, &mut stacks[1]);
        let mut at = [0u8; WALL_BYTES];
        c_api::wall_write(&mut at);
        let going = c_api::world_going();
        let active = c_api::gate_active();
        STATE.buffers.line.with_mut(|line| {
            let mut row = Row::begin(line);
            row.append_text("[X4LAN] NATIVE_GATE TEARDOWN_SAMPLE n=");
            row.append_uint(teardown.samples.get().wrapping_add(1));
            row.append_text(" ms=");
            row.append_u64(ms(teardown.since.get(), now));
            row.append_text(" at=");
            row.append_chars(&at);
            row.append_text(" flag=");
            row.append_int(going);
            row.append_text(" active=");
            row.append_int(active);
            row.append_text(" main=");
            row.append_chars(&stacks[0]);
            row.append_text(" frame=");
            row.append_chars(&stacks[1]);
            row.append_text("\r\n");
            let n = row.length();
            if n > 0 && (n as usize) < line.len() {
                hang_write::write(line, n);
            }
        });
    });
    teardown.samples.bump();
}
