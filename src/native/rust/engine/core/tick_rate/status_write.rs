//! The status row TICK_DYNAMIC (gate.tick_dynamic_status): "dynamic= min= max= hz= epoch= pending=[-]<start>:<hz>
//! switches= last=<tick>:<from>-><to> lo= hi= entries= copies= load_reports= stalls= test_steps= why=".
use core::ffi::c_int;

use x4::Row;

use super::c_api::tick_hz;
use super::state::{STATE, held};

/// Writes the row (C's trate_status): its length, or 0 when it does not fit.
pub fn write_status(row: &mut Row<'_>) -> c_int {
    let epoch = STATE.epoch.get();
    let newest = (epoch != 0).then(|| held(epoch));
    let pending = STATE.pending.get() != 0;
    let shown = if pending { newest } else { None };
    row.append_text("dynamic=").append_int(STATE.armed.get());
    row.append_text(" min=").append_uint(STATE.min_hz.get());
    row.append_text(" max=").append_uint(STATE.max_hz.get());
    row.append_text(" hz=").append_uint(tick_hz());
    row.append_text(" epoch=").append_u64(epoch);
    row.append_text(" pending=").append_text(if pending { "" } else { "-" });
    row.append_u64(shown.map_or(0, |e| e.start));
    row.append_text(":").append_uint(shown.map_or(0, |e| e.hz));
    row.append_text(" switches=").append_u64(STATE.switches.get());
    row.append_text(" last=").append_u64(STATE.last_tick.get());
    row.append_text(":").append_uint(STATE.last_from.get());
    row.append_text("->").append_uint(STATE.last_to.get());
    row.append_text(" lo=").append_uint(STATE.hz_lo.get());
    row.append_text(" hi=").append_uint(STATE.hz_hi.get());
    row.append_text(" entries=").append_u64(STATE.entries_seen.get());
    row.append_text(" copies=").append_u64(STATE.copies.get());
    row.append_text(" load_reports=").append_u64(STATE.load_reports.get());
    row.append_text(" stalls=").append_u64(STATE.load_stalls.get());
    row.append_text(" test_steps=").append_u64(STATE.test_steps.get());
    row.append_text(" why=").append_ctext(STATE.why.get());
    row.end()
}
