//! The undock_screen_status row.
use x4::{AtomicI64, Ordering, Row};

use super::state::STATE;
use super::types::{SITE_GETUP, SITE_UNDOCK, SITE_UNDOCKED};

/// A counter's value.
fn count(counter: &AtomicI64) -> i64 {
    counter.load(Ordering::SeqCst)
}

/// The undock_screen_status row (udscr_status).
pub fn status(row: &mut Row<'_>) {
    let shown_held = |row: &mut Row<'_>, key: &str, site: u32| {
        row.key(key)
            .append_i64(count(&STATE.shown[site as usize]))
            .append_text("/")
            .append_i64(count(&STATE.held[site as usize]));
    };
    row.int("installed", STATE.installed.get()).ctext("why", STATE.why.get());
    shown_held(row, "undock", SITE_UNDOCK);
    shown_held(row, "undocked", SITE_UNDOCKED);
    shown_held(row, "getup", SITE_GETUP);
    row.key("plan")
        .append_int(STATE.plan_installed.get())
        .append_text("/")
        .append_i64(count(&STATE.plan_shown))
        .append_text("/")
        .append_i64(count(&STATE.plan_held));
}
