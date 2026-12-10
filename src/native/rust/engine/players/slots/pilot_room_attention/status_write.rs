//! The pilot slots row's rat= and rat_why= part (prat_status), after n bytes of it.
use x4::{Ordering, Row};

use super::c_api;
use super::state::STATE;

/// rat_why's text as C's why[32] holds it: "pins:<rva hex>" after a pin failure, else prat_why (C's strcmp of a
/// NULL prat_why faults: so does this).
fn why_text(buffer: &mut [u8; 32]) {
    let why = c_api::why();
    assert!(!why.is_null(), "prat_why NULL (C's strcmp faults)");
    let mut row = Row::begin(buffer);
    if why.is(c"pins") {
        row.append_text("pins:").append_hex(c_api::failed_rva());
    } else {
        row.append_ctext(why);
    }
    row.finish();
}

/// " rat=<installed>:<asked>/<raised>/<recomputed> rat_why=<why>" (one snprintf in C).
pub fn part(row: &mut Row) {
    let mut why = [0u8; 32];
    why_text(&mut why);
    row.append_text(" rat=").append_int(c_api::installed_c()).append_text(":");
    row.append_i64(STATE.asked.load(Ordering::SeqCst)).append_text("/");
    row.append_i64(STATE.raised.load(Ordering::SeqCst)).append_text("/");
    row.append_i64(STATE.recomputed.load(Ordering::SeqCst)).append_text(" rat_why=").append_chars(&why);
}
