//! The join's status fields (pjoin_status_text), written as C's one snprintf wrote them.
use x4::Row;

use super::c_api;
use super::state::STATE;

/// Parking, adoption and the results of restoring rebuilt objects' attention.
pub fn status(row: &mut Row<'_>) {
    row.append_text(" join_park=")
        .append_u64(c_api::park_tick())
        .append_text("/")
        .append_u64(c_api::last_park());
    row.append_text(" parks=")
        .append_i64(c_api::parks())
        .append_text(" bodies=")
        .append_hex(c_api::body_mask());
    row.append_text(" parked=")
        .append_int(c_api::body_parked())
        .append_text(" adopted=")
        .append_hex(c_api::adopted());
    row.append_text(" adopted_ships=").append_uint(STATE.ships_adopted.get());
    row.append_text(" pkat=").append_int(c_api::pk_attn_on());
    for index in 0..3 {
        row.append_text(":").append_u64(c_api::pk_attn_count(index));
    }
}
