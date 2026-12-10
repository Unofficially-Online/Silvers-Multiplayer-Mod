//! MPP_NOTICE rows, one per notice frame, for gate.mpp_notice_rows(): a ring of the frame thread; the oldest are
//! lost past NOTICE_ROWS between two reads.
use x4::{Address, Row};

use super::c_api::{self, sample_u32};
use super::state::STATE;
use super::types::{NOTICE_ROWS, ROW_NAME_BYTES, ROW_ROOM};

/// The event keyword's offset in a cue (its event record at +0x18, as script RNG's SR_CUE reads it).
fn keyword_at(cue_at: Address) -> Address {
    cue_at.offset(x4::data::md_cue::proposed::EVENT)
}

/// The frame's name as `snprintf(cue, 56, "%s", script_rng_current ? name : "-")` leaves it: cut, 0-ended, the
/// bytes after the 0 untouched.
pub fn name_into(cue: &mut [u8; ROW_NAME_BYTES]) {
    let name: &[u8] =
        if c_api::frame_present() != 0 { c_api::frame_name().bytes().unwrap_or_default() } else { b"-" };
    let n = name.len().min(ROW_NAME_BYTES - 1);
    cue[..n].copy_from_slice(&name[..n]);
    cue[n] = 0;
}

/// The bytes of a row's name before its 0 ("-" when empty).
pub fn name_of(cue: &[u8; ROW_NAME_BYTES]) -> &[u8] {
    let n = cue.iter().position(|&b| b == 0).unwrap_or(ROW_NAME_BYTES);
    if n == 0 { b"-" } else { &cue[..n] }
}

/// One MPP_NOTICE row for this notice frame of slot k (mpp_notice_row).
pub fn log_row(cue_at: Address, k: u32) {
    let written = STATE.notice_rows_written.get();
    STATE.notice_rows_written.set(written.wrapping_add(1));
    let at = written as usize % NOTICE_ROWS;
    let keyword = if cue_at.is_null() { 0 } else { sample_u32(keyword_at(cue_at)).unwrap_or(0) };
    let mut row = STATE.notice_rows.at(at);
    row.tick = c_api::issued();
    row.slot = k;
    row.scope = c_api::scope_slot();
    row.keyword = keyword;
    name_into(&mut row.cue);
    STATE.notice_rows.set_at(at, row);
}

/// The rows since the last read into `out`, one per line; their bytes. `out` holds at least one byte (every caller's
/// capacity: C writes out[0] unchecked) (mpp_notice_rows_text).
pub fn write_rows(out: &mut [u8]) -> i32 {
    let capacity = out.len();
    let mut n = 0usize;
    out[0] = 0;
    let written = STATE.notice_rows_written.get();
    if written.wrapping_sub(STATE.notice_rows_read.get()) > NOTICE_ROWS as u32 {
        STATE.notice_rows_read.set(written.wrapping_sub(NOTICE_ROWS as u32));
    }
    while STATE.notice_rows_read.get() != STATE.notice_rows_written.get() && n + ROW_ROOM < capacity {
        let read = STATE.notice_rows_read.get();
        STATE.notice_rows_read.set(read.wrapping_add(1));
        let record = STATE.notice_rows.at(read as usize % NOTICE_ROWS);
        let mut row = Row::begin(&mut out[n..]);
        row.word("MPP_NOTICE")
            .u64("tick", record.tick)
            .uint("slot", record.slot)
            .uint("scope", record.scope)
            .hex("keyword", record.keyword)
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
