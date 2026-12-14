//! Restore the controls of surviving threads by ID, preserving each thread's current flags.
use x4::thread::FLOATING_POINT;
use x4::{CText, float, gate, os};

use super::control_set::{self, CONTROL, TARGET};
use super::{c_api, environment_arm, hook_install};

/// Restore one frozen thread with only the floating-point context requested.
fn restore_worker(index: u32, record: u32) -> bool {
    let Some(worker) = c_api::frozen_thread(index) else {
        return false;
    };
    let Some(mut context) = worker.context(FLOATING_POINT) else {
        return false;
    };
    context.set_mxcsr(control_set::restored(context.mxcsr(), c_api::before(record)));
    c_api::frozen_thread(index).is_some_and(|worker| worker.set_context(&context))
}

/// Restore a recorded caller directly, then scan all recorded IDs for each suspended thread.
pub fn threads() -> u32 {
    let mut restored = 0;
    for record in 0..c_api::RECORDS.get() {
        if c_api::record_id(record) == os::thread_id() && c_api::before(record) & CONTROL != TARGET {
            float::set_mxcsr(control_set::restored(float::mxcsr(), c_api::before(record)));
            restored += 1;
        }
    }
    if c_api::freeze() == 0 {
        return restored;
    }
    for index in 0..c_api::frozen_count() {
        for record in 0..c_api::RECORDS.get() {
            if c_api::record_id(record) == c_api::frozen_id(index)
                && c_api::before(record) & CONTROL != TARGET
                && restore_worker(index, record)
            {
                restored += 1;
            }
        }
    }
    c_api::thaw();
    restored
}

/// Leave the installed flag and thread controls untouched if another owner replaced our hook.
pub fn restore() {
    if c_api::INSTALLED.get() == 0 {
        return;
    }
    if c_api::MODE.get() == environment_arm::DEFAULT {
        if !hook_install::restore() {
            c_api::set_stage(CText::of(c"restore_foreign"));
            return;
        }
        if gate::on_frame_thread() {
            float::set_mxcsr(control_set::restored(float::mxcsr(), c_api::UI_BEFORE.get()));
        }
        threads();
    }
    c_api::INSTALLED.set(0);
    c_api::RESTORED.set(1);
    c_api::set_stage(CText::of(c"restored"));
}
