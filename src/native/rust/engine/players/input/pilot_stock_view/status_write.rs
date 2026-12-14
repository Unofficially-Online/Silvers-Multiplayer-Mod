//! Pilot stock's view fields (C: pview_status): " view=installed/fov/engine/ship/weapon/neutral/samples/unportable
//! view_threads=" and the four phases' fov/engine/ship/weapon reads, comma-separated.
use x4::Row;

use super::c_api;
use super::types::{ENGINE, FOV, PHASES, SHIP, WEAPON};

/// The fields into `row` (begun and ended by the caller).
pub fn status(row: &mut Row<'_>) {
    row.append_text(" view=").append_int(c_api::installed_value());
    for site in [FOV, ENGINE, SHIP, WEAPON] {
        row.append_text("/").append_i64(c_api::calls(site));
    }
    row.append_text("/").append_i64(c_api::neutral());
    row.append_text("/").append_i64(c_api::samples());
    row.append_text("/").append_i64(c_api::unportable());
    for phase in 0..PHASES {
        row.append_text(if phase == 0 { " view_threads=" } else { "," });
        for (n, site) in [FOV, ENGINE, SHIP, WEAPON].into_iter().enumerate() {
            if n != 0 {
                row.append_text("/");
            }
            row.append_i64(c_api::thread_calls(phase, site));
        }
    }
}
