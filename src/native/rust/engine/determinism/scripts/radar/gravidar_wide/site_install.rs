//! Check the wide call and arming conditions, then publish the mode and own the call until stop.
use x4::{CText, gate, os, patch, thread};

use super::c_api as c;
use super::plans_cache;
use super::sort_settle::settle_worker;
use super::state::{fail, refuse};
use super::types::{OFF, SORT, WIDE};
use super::x4_needs::{self, DISPATCH, THUNK, pinned, site, sort_pinned};

/// Only the four-byte relative displacement is exchanged. Flush the entire five-byte instruction.
pub fn swap(expected: i32, value: i32) -> bool {
    let rel = site().offset(1);
    (rel.value() & 63) <= 60 && patch::swap_code_flushing(rel, expected as u32, value as u32, site(), 5)
}

/// Check both the original target and the replacement's signed reach before saving either displacement.
pub fn prepare() -> bool {
    let Some([0xe8, a, b, d, e]) = site().read::<[u8; 5]>() else {
        return false;
    };
    let original = i32::from_le_bytes([a, b, d, e]);
    let next = site().offset(5).value();
    if next.wrapping_add_signed(original as isize) != x4_needs::apply().value() {
        return false;
    }
    let thunk = DISPATCH.code().map_or(THUNK as usize, |slot| slot.address().value());
    let Ok(patched) = i32::try_from((thunk as isize).wrapping_sub(next as isize)) else {
        return false;
    };
    c::original_rel.set(original);
    c::patched_rel.set(patched);
    true
}

/// An uninstalled module owns no bytes to check.
pub fn owned() -> bool {
    c::installed.get() == 0 || site().offset(1).load_plain::<i32>() == c::patched_rel.get()
}

/// Start a new measurement without changing whether cached plans are enabled.
fn reset() {
    c::last.set(0);
    c::pending.set(0);
    c::set_record(x4::Address::NULL);
    c::hint.set(0);
    for value in [&c::late, &c::max, &c::direct, &c::flushes, &c::entries, &c::kept, &c::calls] {
        value.set(0);
    }
    c::clear_failures();
    c::perm_used.set(0);
    c::sorted_count.set(0);
    c::permuted.set(0);
    for value in [&c::unmapped, &c::sectors, &c::moved, &c::settles, &c::sorts] {
        value.set(0);
    }
    c::order_hash.set(0);
    for value in [&c::step_qpc_max, &c::step_qpc, &c::sort_qpc, &c::unnamed_now] {
        value.set(0);
    }
    plans_cache::flush();
    for value in [&c::plan_asks, &c::plan_flushes, &c::plan_misses, &c::plan_hits] {
        value.set(0);
    }
}

/// Wide mode requires a live dispatch slot. Sorting requires the gated worker and identity table.
pub fn arm(mode: i32, gated: bool) -> bool {
    if c::armed.get() != 0 {
        return gate::active() && c::mode.get() == mode && (mode != WIDE || c::installed.get() != 0);
    }
    if !matches!(mode, WIDE | SORT)
        || !gate::active()
        || (gate::boot_mode() != 0 && gate::boot_phase() != 0)
        || gate::tick() != 0
        || !gate::on_frame_thread()
    {
        return false;
    }
    if mode == WIDE && (DISPATCH.code().is_none() || !DISPATCH.ready()) {
        return refuse(c"thunk");
    }
    if mode == SORT && (!gated || c::identity_installed() == 0) {
        return refuse(c"needs");
    }
    if !pinned() || (mode == SORT && !sort_pinned()) {
        return refuse(c"pins");
    }
    if mode == WIDE && !prepare() {
        return refuse(c"site");
    }
    reset();
    c::mode.set(mode);
    c::set_active(1);
    if mode == WIDE && !swap(c::original_rel.get(), c::patched_rel.get()) {
        c::set_active(0);
        c::mode.set(OFF);
        return refuse(c"swap");
    }
    c::installed.set(i32::from(mode == WIDE));
    c::armed.set(1);
    c::restored.set(0);
    c::set_stage(CText::of(c"armed"));
    true
}

/// Surface the first failure, then check call ownership before the code fingerprints.
pub fn check() -> bool {
    if c::failures_interlocked() != 0 {
        return false;
    }
    if !owned() {
        fail(CText::of(c"call_changed"));
    } else if !pinned() || (c::mode.get() == SORT && !sort_pinned()) {
        fail(CText::of(c"pins_changed"));
    } else {
        return true;
    }
    false
}

/// Deactivate before the reverse exchange. Finish an already published sort if the worker goes idle.
pub fn restore() {
    if c::armed.get() == 0 {
        return;
    }
    c::set_active(0);
    if c::installed.get() != 0 && swap(c::patched_rel.get(), c::original_rel.get()) {
        c::installed.set(0);
    }
    let worker = x4_needs::worker();
    let start = os::tick_count64();
    while !worker.is_null() && c::permuted.get() != 0 {
        if settle_worker(worker) < 0 || os::tick_count64().wrapping_sub(start) >= 5000 {
            break;
        }
        thread::sleep(1);
    }
    c::restored.set(i32::from(c::installed.get() == 0 && c::permuted.get() == 0));
}
