//! The " discovery=installed/asked/own/passes/listed/refused/why" part of the MPP status row (C: ofd_status).
use x4::Row;

use super::c_api;

/// The part into `row` (continued and measured by the caller).
pub fn status(row: &mut Row<'_>) {
    row.key("discovery");
    row.append_int(c_api::installed_value());
    for count in [c_api::asked(), c_api::own(), c_api::passes(), c_api::listed_count(), c_api::refused()] {
        row.append_text("/").append_i64(count);
    }
    row.append_text("/").append_ctext(c_api::why());
}
