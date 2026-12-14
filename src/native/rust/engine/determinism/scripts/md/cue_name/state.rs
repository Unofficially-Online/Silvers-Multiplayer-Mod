//! What cue naming keeps: the refusals counted by every module that names cues (Interlocked, any thread) and the
//! first refusal's text (written once, by the thread whose count was the first). C-named fields are test-visible.
use core::ffi::c_char;

use x4::{AtomicI64, Cell};

/// The refusal text's bytes (C's `char cue_path_refusal[200]`).
pub const REFUSAL_TEXT: usize = 200;

/// The counter and the first refusal (C's cue_name.h statics).
#[repr(C, align(16))]
pub struct State {
    /// Paths refused so far (C's cue_path_refusals; status cue_refused=).
    pub refusals: AtomicI64,
    /// The first refusal's text, "-" before one (C's cue_path_refusal; status cue_refusal=).
    pub refusal: Cell<[c_char; REFUSAL_TEXT]>,
}

/// "-" and zeros (C's `= "-"`).
const fn dash() -> [c_char; REFUSAL_TEXT] {
    let mut text = [0; REFUSAL_TEXT];
    text[0] = b'-' as c_char;
    text
}

/// The one state.
pub static STATE: State = State { refusals: AtomicI64::new(0), refusal: Cell::new(dash()) };
