//! The initial census runs before the first admitted frame. Later worker samples skip tick zero.
use x4::c::flag;
use x4::{CText, float, gate};

use super::{c_api, control_set, hook_install};

/// Disabled mode, also the fallback for unknown Lua strings.
pub const OFF: i32 = 0;
/// Record and repair MXCSR on all X4 threads.
pub const DEFAULT: i32 = 1;
/// Count only, leaving every thread's environment unchanged.
pub const OBSERVE: i32 = 2;
/// Minimum ticks after a successful sample before resampling workers.
pub const SAMPLE_TICKS: u64 = 600;

/// Remember the stage at which the attempt stopped.
fn refuse(stage: CText) -> bool {
    c_api::set_stage(stage);
    false
}

/// Start a new histogram without resetting the lifetime repair and sample counts.
fn begin_census() {
    c_api::KINDS.set(0);
    c_api::RECORDS.set(0);
    c_api::reset_failures();
    c_api::RESTORED.set(0);
    c_api::UI_BEFORE.set(float::mxcsr());
    control_set::count(c_api::UI_BEFORE.get());
}

/// Add the recorded counts of every distinct non-target pattern.
fn count_mismatches() {
    c_api::MISMATCHES.set(0);
    for i in 0..c_api::KINDS.get() {
        if c_api::value(i) != control_set::TARGET {
            c_api::MISMATCHES.set(c_api::MISMATCHES.get().wrapping_add(c_api::occurrences(i)));
        }
    }
}

/// Visit the suspended threads and thaw them before reporting a failed hook swap.
pub fn arm(mode: i32) -> bool {
    if c_api::INSTALLED.get() != 0 {
        return gate::active() && c_api::MODE.get() == mode;
    }
    if !matches!(mode, DEFAULT | OBSERVE) {
        return false;
    }
    if !gate::active()
        || gate::tick() != 0
        || (gate::boot_mode() != 0 && gate::boot_phase() != 0)
        || !gate::on_frame_thread()
    {
        return refuse(CText::of(c"state"));
    }
    if !hook_install::pins() || hook_install::state() != 0 {
        return refuse(CText::of(c"pins"));
    }
    begin_census();
    if c_api::freeze() == 0 {
        return refuse(CText::of(c"freeze"));
    }
    c_api::SET_AT_ARM.set(c_api::visit(flag(mode == DEFAULT), 1));
    let hooked = mode != DEFAULT || hook_install::install();
    c_api::thaw();
    if !hooked {
        return refuse(CText::of(c"hook"));
    }
    count_mismatches();
    if mode == DEFAULT {
        float::set_mxcsr(control_set::fixed(c_api::UI_BEFORE.get()));
    }
    c_api::MODE.set(mode);
    c_api::INSTALLED.set(1);
    c_api::LAST_SAMPLE.set(0);
    c_api::set_stage(CText::of(c"armed"));
    true
}

/// Repair the gate hook's own thread only while the start hook still belongs to us.
fn repair_current() -> bool {
    if hook_install::state() != 1 {
        c_api::set_stage(CText::of(c"hook_changed"));
        c_api::count_failure();
        return false;
    }
    let csr = float::mxcsr();
    if csr & control_set::CONTROL != control_set::TARGET {
        float::set_mxcsr(control_set::fixed(csr));
        c_api::count_repair();
    }
    true
}

/// Check ownership every frame and sample other threads on the first nonzero tick and periodically.
pub fn tick(tick: u64) -> bool {
    if c_api::INSTALLED.get() == 0 {
        return true;
    }
    if c_api::MODE.get() == DEFAULT && !repair_current() {
        return false;
    }
    if tick != 0 && (c_api::sampled() == 0 || tick >= c_api::LAST_SAMPLE.get().wrapping_add(SAMPLE_TICKS)) {
        c_api::LAST_SAMPLE.set(tick);
        if c_api::freeze() != 0 {
            let changed = c_api::visit(flag(c_api::MODE.get() == DEFAULT), 0);
            c_api::thaw();
            c_api::add_repairs(changed);
            c_api::count_sample();
        }
    }
    true
}
