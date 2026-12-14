//! The INPUT_FEEDBACK rows: one per worker call into the ring (UI thread), read since the last call into text
//! (main thread).
use core::sync::atomic::Ordering;

use x4::Row;

use super::c_api;
use super::state::STATE;
use super::types::{KIND_PASSED, ROW_ROOM, ROWS};

/// The kinds' words, by KIND_OWN, KIND_HELD, KIND_PASSED.
const KINDS: [&str; 3] = ["own", "held", "passed"];

/// What one worker call leaves in the ring.
pub struct Call {
    /// The entry the worker returns to (an address).
    pub site: usize,
    /// That entry's caller (an address; 0 none).
    pub caller: usize,
    /// The input's slot (0: none).
    pub owner: u32,
    /// KIND_OWN, KIND_HELD or KIND_PASSED.
    pub kind: u32,
    /// The worker's line argument.
    pub line: i32,
    /// The text option as it came.
    pub text: i32,
    /// The voice option as it came.
    pub voice: i32,
    /// The manager's state.
    pub state: u32,
    /// The worker drew from the thread's word.
    pub drew: bool,
}

/// One row at the ring's next place, fields in C's order (C: ifb_row).
pub fn row(call: &Call) {
    let at = STATE.rows_written.fetch_add(1, Ordering::SeqCst);
    let entry = &STATE.rows[(at as u64 % ROWS as u64) as usize];
    entry.tick.set(x4::gate::tick());
    entry.owner.set(call.owner as u8);
    entry.kind.set(call.kind as u8);
    entry.line.set(call.line);
    entry.text.set(call.text as u8);
    entry.voice.set(call.voice as u8);
    entry.state.set(call.state as u8);
    entry.drew.set(u8::from(call.drew));
    entry.site.set(c_api::image_rva(call.site));
    entry.caller.set(c_api::image_rva(call.caller));
}

/// The rows since the last call, one line each; the bytes written (C: ifb_rows_text).
pub fn rows_text(out: &mut [u8]) -> i32 {
    let capacity = out.len();
    let mut n: usize = 0;
    let written = STATE.rows_written.load(Ordering::SeqCst);
    if written - STATE.rows_read.get() > ROWS as i64 {
        STATE.rows_read.set(written - ROWS as i64);
    }
    if let Some(first) = out.first_mut() {
        *first = 0;
    }
    while STATE.rows_read.get() < written && n + ROW_ROOM < capacity {
        let entry = &STATE.rows[(STATE.rows_read.get() as u64 % ROWS as u64) as usize];
        // a copy first, as C's `const ifb_row_t r = ...`
        let (tick, owner, kind, site, caller) =
            (entry.tick.get(), entry.owner.get(), entry.kind.get(), entry.site.get(), entry.caller.get());
        let (line, text_option, voice, state, drew) =
            (entry.line.get(), entry.text.get(), entry.voice.get(), entry.state.get(), entry.drew.get());
        let mut text = Row::begin(&mut out[n..]);
        text.word("INPUT_FEEDBACK");
        text.u64("tick", tick);
        text.uint("slot", u32::from(owner));
        text.text("kind", KINDS[if u32::from(kind) < 3 { kind as usize } else { KIND_PASSED as usize }]);
        text.hex("site", site);
        text.hex("caller", caller);
        text.int("line", line);
        text.uint("text", u32::from(text_option));
        text.uint("voice", u32::from(voice));
        text.uint("state", u32::from(state));
        text.key("drew");
        text.append_uint(u32::from(drew));
        text.append_text("\n");
        if !text.fits() {
            break;
        }
        n += text.length() as usize;
        STATE.rows_read.set(STATE.rows_read.get() + 1);
    }
    n as i32
}
