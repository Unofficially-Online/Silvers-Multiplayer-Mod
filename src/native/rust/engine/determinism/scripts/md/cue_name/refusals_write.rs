//! A refused path as comma-separated name=value pairs (no spaces or '|': the hot join's check names and fields),
//! and the modules' refusals: counted, the first one's text kept (status cue_refused=, cue_refusal=) (C's
//! cue_path_head, cue_path_text, cue_path_refused).
use core::ffi::c_char;

use x4::{Ordering, Row};

use super::state::{REFUSAL_TEXT, STATE};
use super::types::{BAD_LEVEL, BAD_SCRIPT, BAD_SLOT, BAD_STRING, NAMELESS_ROOT, Path, TOO_DEEP, TOO_LONG};

/// A refusal's first fields: its check, then (comma-separated from here on) the static cue.
fn head(row: &mut Row<'_>, p: &Path, check: &str) {
    row.text("check", check);
    row.separator(",");
    row.hex_u64("static", p.cue as u64);
}

/// The refusal of `p` into `row` (C's cue_path_text after its status_begin); an unknown check: "check=none".
pub fn text(row: &mut Row<'_>, p: &Path) {
    match p.check {
        BAD_SCRIPT => {
            head(row, p, "static_script");
            row.hex_u64("script", p.script as u64);
            row.u64("size", p.size);
        }
        BAD_LEVEL => {
            head(row, p, "static_parent");
            row.hex_u64("at", p.at as u64);
            row.uint("depth", p.depth);
            row.hex_u64("vtable", p.vtable as u64);
            row.hex_u64("def", p.def as u64);
            row.hex_u64("script", p.own as u64);
            row.hex_u64("expected", p.script as u64);
        }
        TOO_DEEP => {
            head(row, p, "static_depth");
            row.hex_u64("at", p.at as u64);
            row.uint("depth", p.depth);
        }
        BAD_STRING => {
            head(row, p, "static_string");
            row.hex_u64("at", p.at as u64);
            row.u64("size", p.size);
        }
        NAMELESS_ROOT => {
            head(row, p, "static_root");
            row.hex_u64("root", p.at as u64);
            row.uint("depth", p.depth);
        }
        BAD_SLOT => {
            head(row, p, "static_slot");
            row.hex_u64("at", p.at as u64);
            row.hex_u64("parent", p.parent as u64);
            row.uint("slots", p.slots);
            row.int("why", p.why);
        }
        TOO_LONG => {
            head(row, p, "static_long");
            row.hex_u64("at", p.at as u64);
            row.uint("depth", p.depth);
        }
        _ => {
            row.text("check", "none");
        }
    }
}

/// Count a refusal; the first one's text is kept (C's cue_path_refused: InterlockedIncrement64 answering 1).
pub fn refused(p: &Path) {
    if STATE.refusals.fetch_add(1, Ordering::SeqCst) != 0 {
        return;
    }
    let mut kept = [0u8; REFUSAL_TEXT];
    let mut row = Row::begin(&mut kept);
    text(&mut row, p);
    if row.length() > 0 {
        STATE.refusal.set(kept.map(|b| b as c_char));
    }
}
