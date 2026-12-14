//! The SWARM_SEED status row (C's swseed_status).
use x4::{Row, image};

use super::session_arm::site_read;
use super::state::STATE;

/// installed= why= site=.
pub fn status_write(row: &mut Row<'_>) {
    row.int("installed", STATE.installed.get());
    row.ctext("why", STATE.why.get());
    let site = if image::base().is_null() { 0 } else { site_read() };
    row.hex_digits("site", u32::from(site), 2);
}
