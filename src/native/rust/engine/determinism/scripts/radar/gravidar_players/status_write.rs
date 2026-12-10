//! The GRAVIDAR_PLAYERS status row and the scanned marks' tail of the GRAVIDAR_OVERLAP row.
use x4::Row;

use super::c_api::{schedule_divisor, schedule_turn_set};
use super::state::STATE;

/// The GRAVIDAR_PLAYERS status row.
pub fn write_status(row: &mut Row<'_>) -> i32 {
    let wait_us = STATE.wait_us.get();
    let wait_n = STATE.wait_n.get();
    row.int("installed", STATE.installed.raw());
    row.u64("passes", STATE.passes.get());
    row.u64("extra", STATE.extra.get());
    row.uint("last", STATE.last.get());
    row.u64("shared", STATE.shared.get());
    row.u64("nowhere", STATE.nowhere.get());
    row.hex64("list", STATE.list.get());
    row.key("wait_on");
    row.append_u64(wait_us[1]);
    row.append_text("/");
    row.append_u64(wait_n[1]);
    row.key("wait_off");
    row.append_u64(wait_us[0]);
    row.append_text("/");
    row.append_u64(wait_n[0]);
    row.int("restored", STATE.restored.raw());
    row.ctext("stage", STATE.stage.get());
    row.u64("failures", STATE.failures.get());
    row.end()
}

/// The tail of GRAVIDAR_OVERLAP (a continued row): the scanned marks' counts and the turn's divisor; 0 when neither
/// the marks nor the AI schedule's turn are on, negative when it does not fit.
pub fn write_scan_status(row: &mut Row<'_>) -> i32 {
    row.key("scanned");
    row.append_u64(STATE.scan_steps.get());
    row.append_text("/");
    row.append_u64(STATE.scan_sorted.get());
    row.append_text("/");
    row.append_u64(STATE.scan_all.get());
    row.u64("turn", schedule_divisor());
    row.end_or_negative()
}

/// Whether the scanned tail is written (C's `gscan_on || ai_sched_turn`).
pub fn scan_status_due() -> bool {
    STATE.scan_on.is_set() || schedule_turn_set()
}
