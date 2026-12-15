//! Trace configuration before admission, ownership checks during ticks and restoration at stop.
use core::ffi::CStr;

use x4::{Address, CText, os};

use super::types::{BODIES, BODY_RING, Body, BodyRow, CHILD_RING, CHILD_TICKS, CONTACT_RING, Child, Contact};
use super::types::{ROW_TICKS, STEP_RING, Step};
use super::{c_api as c, sites, steps, x4_needs};

/// Tick failure code consumed by the core gate.
pub const STOP: u32 = 133;

/// Refusal during arming leaves the failure counter unchanged.
fn refuse(why: &'static CStr) -> bool {
    c::set_stage(CText::of(why));
    false
}

/// Allocate the exact record count in zero-filled gate memory.
fn storage<T>(count: u64) -> Address {
    os::alloc(size_of::<T>() * count as usize).unwrap_or(Address::NULL)
}

/// Reuse successful allocations on retries. Try every missing allocation before testing the result.
fn reserve() -> bool {
    if c::has_list() == 0 {
        c::set_list(storage::<Body>(u64::from(BODIES)));
        c::keep_list();
    }
    if c::has_ids() == 0 {
        c::set_ids(storage::<u32>(u64::from(BODIES)));
        c::keep_ids();
    }
    if c::has_steps() == 0 {
        c::set_steps(storage::<Step>(STEP_RING));
        c::keep_steps();
    }
    if c::has_bodies() == 0 {
        c::set_bodies(storage::<BodyRow>(BODY_RING));
        c::keep_bodies();
    }
    if c::has_contacts() == 0 {
        c::set_contacts(storage::<Contact>(CONTACT_RING));
        c::keep_contacts();
    }
    if c::stub().is_null() {
        c::set_stub(c::allocate(x4_needs::CALL, sites::PAGE as u32));
    }
    c::has_list() != 0
        && c::has_ids() != 0
        && c::has_steps() != 0
        && c::has_bodies() != 0
        && c::has_contacts() != 0
        && !c::stub().is_null()
}

/// Check the required world identity provider and all original image sites before writing.
pub fn arm(ticks: u32) -> bool {
    if c::installed() != 0 {
        return c::active() != 0 && c::row_ticks() == ticks;
    }
    if c::active() == 0
        || c::boot_mode() == 0
        || c::phase() != 0
        || c::issued() != 0
        || c::on_ui() == 0
        || ticks > ROW_TICKS
    {
        return false;
    }
    if c::identities() == 0 {
        return refuse(c"needs");
    }
    if !sites::verified() {
        return refuse(c"pins");
    }
    if sites::call_state() != 0 {
        return refuse(c"site");
    }
    if !sites::originals() {
        return refuse(c"entry");
    }
    if !reserve() {
        return refuse(c"memory");
    }
    if !sites::write() {
        return refuse(c"stub");
    }
    c::reset_rows();
    c::reset_faults();
    c::reset_totals();
    c::tick.set(u64::MAX);
    c::tick_steps.set(0);
    c::set_restored(0);
    c::reset_step();
    c::set_last(ticks);
    if !sites::acquire() {
        return refuse(c"cas");
    }
    c::set_installed(1);
    c::set_stage(CText::of(c"armed"));
    true
}

/// The three optional row settings share the same pre-admission checks on first use.
fn configurable() -> bool {
    c::installed() != 0 && c::active() != 0 && c::issued() == 0 && c::on_ui() != 0
}

/// Child rows use an independent window and an optional ring.
pub fn children(ticks: u32, first: u32) -> bool {
    if c::child_ticks() != 0 {
        return c::installed() != 0 && c::child_ticks() == ticks && c::child_from() == first;
    }
    if !configurable() || ticks == 0 || ticks > CHILD_TICKS || first == 0 || first > ticks {
        return false;
    }
    if c::has_children() == 0 {
        c::set_children(storage::<Child>(CHILD_RING));
        c::keep_children();
    }
    if c::has_children() == 0 {
        return refuse(c"memory");
    }
    c::reset_children();
    c::set_child_ticks(ticks);
    c::set_child_from(first);
    true
}

/// Saved rows may be requested again after activation.
pub fn saved() -> bool {
    if c::saved_rows() != 0 {
        return c::installed() != 0;
    }
    if !configurable() || c::row_ticks() == 0 {
        return false;
    }
    c::set_saved(1);
    true
}

/// Once a non-default first tick is set, only a matching repeat succeeds.
pub fn from_tick(first: u32) -> bool {
    if c::row_from() != 1 {
        return c::installed() != 0 && c::row_from() == first;
    }
    if !configurable() || first == 0 || first > c::row_ticks() {
        return false;
    }
    c::set_first(first);
    true
}

/// Check outstanding failures before ownership and immutable pins, in that order.
pub fn check() -> bool {
    if c::failed() != 0 {
        return false;
    }
    let why = if !sites::owned() {
        c"site_changed"
    } else if !sites::verified() {
        c"block_changed"
    } else {
        return true;
    };
    steps::fail(CText::of(why));
    false
}

/// A foreign slot or a changed call keeps the trace installed until a successful retry.
pub fn restore() {
    if c::installed() != 0 {
        sites::unhook();
        if c::swapped() == 0 && c::call_done.get() == 0 {
            c::set_installed(0);
            c::set_restored(1);
        }
    }
}
