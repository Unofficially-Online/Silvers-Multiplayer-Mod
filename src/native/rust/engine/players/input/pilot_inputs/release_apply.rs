//! Prepare all slot records and the controls visible to the pathing pass.
use core::ffi::CStr;

use x4::CText;

use super::c_api::{self as c, Pass};
use super::controls_apply;
use super::records_apply;
use super::records_latch;
use super::slot_resolve;
use super::types::SUPPRESS_LEAD;

/// Sample control state on both sides of a join without changing ownership.
fn note(pass: &Pass, side: &'static CStr, tick: u64) {
    controls_apply::note(
        CText::of(side),
        tick,
        pass.controls.counter,
        pass.controls.contexts,
        pass.flight,
        pass.authority,
    );
}

/// A join inside a running window must resume on the very first tick after the save.
fn joining(pass: &Pass, tick: u64) -> Result<(), &'static CStr> {
    let base = c::join_base();
    let first = base.wrapping_add(1);
    if base != 0
        && first.wrapping_add(5) > c::start.get()
        && first <= c::stop.get().wrapping_add(2)
        && c::resume_done.get() == 0
    {
        note(pass, c"joiner", tick);
        if c::resume_enabled.get() == 0 || tick != first {
            return Err(c"join_inside_window");
        }
        c::resume_pending.set(1);
    }
    if c::park_tick.get() != 0 && tick == c::park_tick.get() {
        note(pass, c"session", tick);
    }
    Ok(())
}

/// Resolve every slot, including failures, before resuming the joiner's controls.
fn prepare(pass: &Pass, tick: u64) -> Result<(), &'static CStr> {
    joining(pass, tick)?;
    if c::installed.get() == 0 && !super::entry_install::install() {
        return Err(c"install");
    }
    c::clear_applied();
    c::clear_receipt();
    pass.publish_registry();
    let mut index = 0;
    while index < c::slot_count.get() {
        slot_resolve::resolve(c::slot(index), pass.registry, pass.player);
        index += 1;
    }
    if c::resume_pending.get() != 0 {
        c::resume_pending.set(0);
        if c::resume(tick, pass.controller()) == 0 {
            return Err(c"join_resume");
        }
        c::resume_done.set(1);
    }
    Ok(())
}

/// Without native piloting, park three ticks early and release after the last tick.
fn park(pass: &Pass, tick: u64) -> Result<(), &'static CStr> {
    if tick == c::start.get().wrapping_sub(SUPPRESS_LEAD) && !pass.controls.take() {
        return Err(c"controls_take");
    }
    if tick > c::start.get().wrapping_sub(SUPPRESS_LEAD)
        && tick <= c::stop.get()
        && !pass.controls.check(pass.flight, pass.authority)
    {
        return Err(c"authority_lost");
    }
    if tick == c::stop.get().wrapping_add(1) {
        pass.controls.release();
    }
    Ok(())
}

/// Failures from the native pass and record selection already have their own diagnostics.
pub fn before_release(pass: Pass) -> bool {
    if c::armed.get() == 0 {
        return true;
    }
    let tick = c::issued();
    c::publish_live(0);
    if let Err(stage) = prepare(&pass, tick) {
        c::set_stage(CText::of(stage));
        return false;
    }
    if c::suppress.get() != 0 && c::native_armed() != 0 {
        if !pass.native(tick) {
            return false;
        }
    } else if c::suppress.get() != 0
        && let Err(stage) = park(&pass, tick)
    {
        c::set_stage(CText::of(stage));
        return false;
    }
    if !records_apply::frame(tick) {
        return false;
    }
    records_latch::pending(tick);
    c::frame_tick.set(tick);
    c::frames.set(c::frames.get().wrapping_add(1));
    c::set_stage(CText::of(c"live"));
    c::publish_live(1);
    true
}
