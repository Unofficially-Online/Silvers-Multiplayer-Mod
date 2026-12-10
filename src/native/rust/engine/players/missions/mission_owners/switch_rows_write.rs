//! MPP_SWITCH rows for gate.mpp_notice_rows, after the notices: each switch to an owner's scope and each refusal
//! with its reason. A ring of the frame thread; the oldest are lost past SWITCH_ROWS between reads.
use x4::{CText, Row};

use super::c_api;
use super::notice_rows_write::{name_into, name_of};
use super::state::STATE;
use super::types::{ROW_ROOM, SWITCH_ROWS};

/// One MPP_SWITCH row: owner k, the scope j it was heard in, the result (mpp_switch_row).
pub fn log_row(k: u32, j: u32, why: CText) {
    let written = STATE.switch_rows_written.get();
    STATE.switch_rows_written.set(written.wrapping_add(1));
    let at = written as usize % SWITCH_ROWS;
    let mut row = STATE.switch_rows.at(at);
    row.tick = c_api::issued();
    row.slot = k;
    row.scope = j;
    row.why = why;
    name_into(&mut row.cue);
    STATE.switch_rows.set_at(at, row);
}

/// The rows since the last read into `out`, one per line; their bytes (mpp_switch_rows_text).
pub fn write_rows(out: &mut [u8]) -> i32 {
    let capacity = out.len();
    let mut n = 0usize;
    if capacity != 0 {
        out[0] = 0;
    }
    let written = STATE.switch_rows_written.get();
    if written.wrapping_sub(STATE.switch_rows_read.get()) > SWITCH_ROWS as u32 {
        STATE.switch_rows_read.set(written.wrapping_sub(SWITCH_ROWS as u32));
    }
    while STATE.switch_rows_read.get() != STATE.switch_rows_written.get() && n + ROW_ROOM < capacity {
        let read = STATE.switch_rows_read.get();
        STATE.switch_rows_read.set(read.wrapping_add(1));
        let record = STATE.switch_rows.at(read as usize % SWITCH_ROWS);
        let mut row = Row::begin(&mut out[n..]);
        row.word("MPP_SWITCH")
            .u64("tick", record.tick)
            .uint("slot", record.slot)
            .uint("scope", record.scope)
            .ctext("result", record.why)
            .key("cue")
            .append_chars(name_of(&record.cue))
            .append_text("\n");
        if !row.fits() {
            break;
        }
        n += row.length() as usize;
    }
    n as i32
}
