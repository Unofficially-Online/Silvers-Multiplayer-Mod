//! The joiner's admission: the session's words written into its own controller when that steers the same ship
//! (C's jpctl_admit and jpctl_apply_text). Main thread, inside join_admit, before the pass of T.
use x4::CText;

use super::c_api::{package_lua, pctl_offset};
use super::controller_read::read_controller;
use super::lines_decode::{decode_line, decode_words};
use super::state::STATE;
use super::types::WORDS;

/// The admission's extra write (jadmit_extra): the package's join_pctl line onto the controller; names the outcome.
pub fn admit() {
    if !STATE.armed.is_set() {
        return;
    }
    if !STATE.text.with_mut(|text| decode_line(b"join_pctl", package_lua(), text)) {
        STATE.why.set(CText::of(c"no_line"));
        return;
    }
    let decoded = STATE.text.with_mut(|text| {
        let line = &text[..text.iter().position(|&c| c == 0).unwrap_or(text.len())];
        (line != b"-").then(|| decode_words(line))
    });
    match decoded {
        None => STATE.why.set(CText::of(c"saver_none")),
        Some(words) => {
            apply_words(words);
        }
    }
}

/// A whole line (the bytes before its 0) onto the controller: true when written; names the outcome.
pub fn apply_text(text: &[u8]) -> bool {
    apply_words(decode_words(text))
}

/// The decoded line onto the controller when it steers that ship (plain 8-byte stores in the table's order).
fn apply_words(decoded: Option<(u64, [u64; WORDS])>) -> bool {
    let Some((want, words)) = decoded else {
        STATE.why.set(CText::of(c"shape"));
        return false;
    };
    let Some((controller, runtime)) = read_controller() else {
        STATE.why.set(CText::of(c"no_controller"));
        return false;
    };
    if runtime != want {
        STATE.why.set(CText::of(c"other_ship"));
        return false;
    }
    for (i, &word) in words.iter().enumerate() {
        controller.offset(usize::from(pctl_offset(i as u32))).store_plain::<u64>(word);
    }
    STATE.written.set(STATE.written.get().wrapping_add(1));
    STATE.why.set(CText::of(c"written"));
    true
}
