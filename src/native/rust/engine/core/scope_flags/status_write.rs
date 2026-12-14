//! The scope_flags_status row with signed counters and the last disagreement.
use x4::Row;

use super::c_api as c;
use super::types::{CACHE, CACHE_QUERY, CAMERA, RENDER, VIEW_QUERY};

/// Show calls and current depth in hook order.
fn scope(row: &mut Row<'_>, name: &str, index: usize) {
    row.append_text(name).append_i64(c::entries(index));
    row.append_text("/").append_int(c::depth(index));
}

/// Show all requests, walks spared and comparisons for one query.
fn query(row: &mut Row<'_>, name: &str, index: usize) {
    row.append_text(name).append_i64(c::asked(index));
    row.append_text("/").append_i64(c::spared(index));
    row.append_text("/").append_i64(c::compared(index));
}

/// Use the low two mode bits and count readiness only for the current UI thread.
pub fn write(row: &mut Row<'_>) -> i32 {
    let modes = ["off", "on", "verify", "walk"];
    row.append_text("installed=").append_int(c::installed.get());
    row.append_text(" mode=").append_text(modes[(c::mode.get() & 3) as usize]);
    let ready = c::ready.get() != 0 && c::ready.get() == c::ui_thread();
    row.append_text(" ready=").append_int(i32::from(ready));
    row.append_text(" intact=").append_int(c::intact.get());
    row.append_text(" stage=").append_ctext(c::stage_text());
    scope(row, " camera=", CAMERA);
    scope(row, " cache=", CACHE);
    scope(row, " render=", RENDER);
    query(row, " view=", VIEW_QUERY);
    query(row, " cache_q=", CACHE_QUERY);
    row.append_text(" failures=").append_i64(c::failures());
    row.append_text(" last=").append_uint(c::last_query());
    row.append_text(":").append_uint(c::last_walk());
    row.append_text("/").append_uint(c::last_flags());
    row.append_text("@").append_u64(c::last_tick());
    row.append_text(" busy=").append_uint(c::busy.get());
    row.append_text(" top=").append_uint(c::top_tries.get());
    row.append_text(" restored=").append_int(c::restored.get());
    row.append_text(" active=").append_int(c::active.get());
    row.append_text("/").append_i64(c::yes());
    row.append_text("/").append_i64(c::yes_compared());
    row.end()
}
