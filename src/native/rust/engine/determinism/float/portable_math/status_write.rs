//! The PORTABLE_MATH status row (C: pmath_status).
use x4::{Ordering, Row};

use super::c_api;
use super::state::STATE;
use super::types::COUNT;

/// The row into `row` (begun and ended by the caller).
pub fn write_status(row: &mut Row<'_>) {
    row.int("installed", STATE.installed.raw());
    row.uint("sites", COUNT as u32);
    row.int("fma3", STATE.fma3.get());
    row.hex64("kat", STATE.kat_value.get());
    row.int("restored", STATE.restored.raw());
    row.ctext("stage", STATE.stage.get());
    row.uint("attempts", STATE.attempts.get());
    row.uint("busy", STATE.busy.get());
    row.uint("threads", c_api::frozen_max());
    row.i64("failures", STATE.failures.load(Ordering::SeqCst));
    STATE.trig.report(row);
}
