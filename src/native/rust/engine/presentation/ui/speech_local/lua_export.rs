//! Lua: gate.speech_local(), gate.speech_conv_note(id, k), gate.speech_local_frame(), gate.speech_local_status(),
//! gate.speech_local_rows() (UI thread; the probe and the UI replay call them).
use x4::lua::Lua;

use super::c_api;
use super::rows_write::rows_text;
use super::session_arm::{arm, frame};
use super::speakers_write::conv_note;
use super::state::STATE;
use super::status_write::status;

/// The longest decimal runtime ID taken.
const ID_DIGITS: usize = 20;
/// gate.speech_local_status()'s buffer.
const STATUS_BYTES: usize = 2048;

/// gate.speech_local(): 1 armed (C: lua_speech_local).
pub fn speech_local(lua: &mut Lua) -> i32 {
    lua.push_flag(arm());
    1
}

/// gate.speech_conv_note(id, k): at the apply of slot k's conversation start, the person (a decimal runtime ID)
/// speaks for slot k; 1 noted (C: lua_speech_conv_note).
pub fn speech_conv_note(lua: &mut Lua) -> i32 {
    // the text copied out of Lua's string (at most ID_DIGITS bytes are ever read) with its whole length
    let text = lua.text(1).map(|text| {
        let mut digits = [0u8; ID_DIGITS];
        let take = text.len().min(ID_DIGITS);
        digits[..take].copy_from_slice(&text[..take]);
        (digits, text.len())
    });
    let slot = lua.number(2);
    let accepted = c_api::accept_ui();
    let Some((digits, length)) = text.filter(|&(_, length)| {
        accepted && length != 0 && length <= ID_DIGITS && slot >= 1.0 && slot <= f64::from(c_api::SLOTS)
    }) else {
        lua.push_number(0.0);
        return 1;
    };
    let mut id: u64 = 0;
    for &digit in &digits[..length] {
        if !digit.is_ascii_digit() {
            lua.push_number(0.0);
            return 1;
        }
        id = id.wrapping_mul(10).wrapping_add(u64::from(digit - b'0'));
    }
    conv_note(id, x4::float::to_u32_c(slot));
    lua.push_flag(STATE.answer.armed.get() != 0 && id != 0);
    1
}

/// gate.speech_local_frame(): the step's answer (C: lua_speech_local_frame).
pub fn speech_local_frame(lua: &mut Lua) -> i32 {
    let answer = if c_api::accept_ui() { frame() } else { 0 };
    lua.push_number(f64::from(answer));
    1
}

/// gate.speech_local_status(): SPEECH_LOCAL with input_feedback's part; a second part that does not fit cuts the
/// row too (C: lua_speech_local_status).
pub fn speech_local_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(c"speech_local_status", &mut out, |row| {
        let mut n = if c_api::accept_ui() {
            status(row);
            row.end()
        } else {
            0
        };
        if n > 0 && (n as usize) < STATUS_BYTES {
            let mut part = 0;
            row.write_part(|room| {
                part = c_api::feedback_status(room);
                part
            });
            n = if part > 0 { n + part } else { 0 };
        }
        n
    });
    1
}

/// gate.speech_local_rows(): the SPEECH_* and INPUT_FEEDBACK rows since the last call, one per line; nil when none
/// (C: lua_speech_local_rows).
pub fn speech_local_rows(lua: &mut Lua) -> i32 {
    let out = STATE.rows.lua_text.bytes_mut();
    let mut n = if c_api::accept_ui() { rows_text(out) } else { 0 };
    if c_api::accept_ui() {
        n += c_api::feedback_rows_text(&mut out[n as usize..]); // INPUT_FEEDBACK rows
    }
    if n > 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
