//! Pilot native's part of the PILOT_INPUTS status row: the keys native= to restored=, tools parse them in order.
use x4::Row;

use super::c_api::*;
use super::stock;

/// The counters of the row, in its order, as `counter(i)` reads them.
const COUNTERS: u32 = 21;

/// The row's pieces as C's one snprintf writes them (pnat_status's format).
pub fn status(row: &mut Row<'_>) {
    let c: [i64; COUNTERS as usize] = core::array::from_fn(|i| counter(i as u32));
    row.append_text(" native=").append_ctext(stage());
    row.append_text(" mode=").append_text(if stock() { "stock" } else { "native" });
    row.append_text(" live=").append_int(is_live()).append_text(" requests=").append_int(capture_requests());
    row.append_text(" auth=")
        .append_i64(c[0])
        .append_text("/")
        .append_i64(c[1])
        .append_text("/")
        .append_i64(c[2]);
    row.append_text(" natural=").append_uint(natural()).append_text(" flight=").append_uint(flight_seen());
    row.append_text(" assist=").append_uint(assist());
    row.append_text(" vf=")
        .append_i64(c[3])
        .append_text("/")
        .append_i64(c[4])
        .append_text("/")
        .append_i64(c[5]);
    row.append_text(" space=").append_i64(c[6]).append_text("/").append_i64(c[7]);
    row.append_text(" cursor=").append_i64(c[8]).append_text(" windows=").append_i64(c[9]);
    row.append_text(" dispatch=").append_i64(c[10]).append_text("/").append_i64(c[11]).append_text("/");
    row.append_i64(c[12]);
    row.append_text(" refused=").append_i64(c[13]).append_text(" dropped=").append_i64(c[14]);
    row.append_text(" wrapped=").append_i64(c[15]);
    row.append_text(" req=").append_i64(c[16]).append_text("/").append_i64(c[17]);
    row.append_text(" uihold=").append_i64(c[18]).append_text(" passes=").append_i64(c[19]);
    row.append_text(" async=").append_i64(c[20]);
    row.append_text(" stopship=")
        .append_uint(stop_in_menu())
        .append_text(" restored=")
        .append_int(restored());
}

/// After the row's snprintf count `n`: pilot_stock's part in stock mode through `stock_part(n)`; the length, 0
/// when it does not fit (C's `n > 0 && n < capacity ? n : 0`).
pub fn finish(n: i32, capacity: usize, stock_part: impl FnOnce(usize) -> i32) -> i32 {
    let mut n = n;
    if n > 0 && (n as usize) < capacity && stock() {
        let more = stock_part(n as usize);
        if more == 0 {
            return 0;
        }
        n += more;
    }
    if n > 0 && (n as usize) < capacity { n } else { 0 }
}
