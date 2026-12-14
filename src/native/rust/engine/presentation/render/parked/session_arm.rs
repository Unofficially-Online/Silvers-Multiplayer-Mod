//! gate.parked's arming before the start, and a check's failure (C's park_configure, park_fail).
use core::ffi::CStr;

use x4::float::to_u32_c;
use x4::{CText, Ordering};

use super::state::STATE;
use super::types::STRIDE_MAX;

/// A failed check named `why`: stage "failed", a failure counted; false (C's 0).
pub fn fail(why: &'static CStr) -> bool {
    STATE.why.set(CText::of(why));
    STATE.stage.set(CText::of(c"failed"));
    STATE.failures.fetch_add(1, Ordering::SeqCst);
    false
}

/// Armed with one picture every `stride` steps (0 none, a whole number up to STRIDE_MAX) before the start; after
/// it (`started`) only whether armed with the same stride.
pub fn configure(stride: f64, started: bool) -> bool {
    if !stride.is_finite()
        || x4::math::floor(stride) != stride
        || stride < 0.0
        || stride > f64::from(STRIDE_MAX)
    {
        return false;
    }
    if started {
        return STATE.armed.get() != 0 && STATE.stride.get() == to_u32_c(stride);
    }
    STATE.stride.set(to_u32_c(stride));
    STATE.armed.set(1);
    STATE.stage.set(CText::of(c"armed"));
    STATE.why.set(CText::of(c"-"));
    STATE.skipped.set(0);
    STATE.drawn.set(0);
    STATE.failures.swap(0, Ordering::SeqCst);
    true
}
