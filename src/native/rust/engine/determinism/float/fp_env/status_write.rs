//! The floating-point environment row with its histogram in first-seen order.
use x4::Row;

use super::{c_api, environment_arm};

/// Format the raw snprintf subrow independently of the status builder's maximum-width test mode.
fn histogram(values: &mut [u8; 160]) {
    let mut row = Row::begin(values);
    let mut i = 0;
    while i < c_api::KINDS.get() && row.length() < 144 {
        if i != 0 {
            row.append_text(",");
        }
        row.format_u32(c"%04x", c_api::value(i));
        row.format_u32(c":%u", c_api::occurrences(i));
        i += 1;
    }
}

/// Return zero unless the complete status row fits.
pub fn status(row: &mut Row<'_>) -> i32 {
    let mut values = [0; 160];
    histogram(&mut values);
    row.int("installed", c_api::INSTALLED.get());
    let mode = match c_api::MODE.get() {
        environment_arm::DEFAULT => "default",
        environment_arm::OBSERVE => "observe",
        _ => "off",
    };
    row.text("mode", mode);
    row.hex_digits("ui_before", c_api::UI_BEFORE.get(), 4);
    row.uint("threads", c_api::THREADS.get());
    if c_api::KINDS.get() != 0 {
        row.chars("values", &values);
    } else {
        row.text("values", "-");
    }
    row.uint("set_at_arm", c_api::SET_AT_ARM.get());
    row.uint("mismatch_at_arm", c_api::MISMATCHES.get());
    row.i64("started", c_api::started());
    row.i64("repairs_ui", c_api::ui_repairs());
    row.i64("repairs_worker", c_api::worker_repairs());
    row.i64("samples", c_api::samples());
    row.int("restored", c_api::RESTORED.get());
    row.ctext("stage", c_api::stage());
    row.i64("failures", c_api::failures());
    row.end()
}
