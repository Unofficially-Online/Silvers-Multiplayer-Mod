//! Install sound as soon as the worker parks. Other groups need a camera update and idle passes.
use x4::CText;

use super::super::c_api;
use super::super::passes_check::passes_idle;
use super::super::state::PARTS;
use super::super::types::{INSTALL_WAITS, group};

/// The sound sites can run before the first admitted frame.
const EARLY: u32 = 1 << group::SOUND;

/// Armed groups whose sites have yet to be written.
fn pending() -> u32 {
    c_api::armed_groups() & !c_api::installed_groups()
}

/// Install in group order and undo all patches on the first failure.
fn install(mask: u32) -> bool {
    for g in 0..group::COUNT {
        if mask & (1 << g) != 0 && c_api::install_group(g) == 0 {
            c_api::remove_patches();
            return false;
        }
    }
    true
}

/// Publish the install tick before the status text.
fn installed(tick: u64) {
    c_api::set_install_tick(tick);
    c_api::set_stage(CText::of(c"installed"));
}

/// Try the early groups, leaving them pending for the normal check if the worker is still running.
fn early(tick: u64, mask: u32) -> Option<u32> {
    if mask & EARLY == 0 {
        return Some(mask);
    }
    if c_api::worker_parked() == 0 {
        PARTS.early_waits.bump();
        return Some(mask);
    }
    if !install(mask & EARLY) {
        return None;
    }
    PARTS.early_tick.set(tick);
    let rest = mask & !EARLY;
    if rest == 0 {
        installed(tick);
    }
    Some(rest)
}

/// After the usual traffic join, allow a bounded wait for the worker and the armed passes.
pub fn point(tick: u64) -> i32 {
    if !super::super::load_traffic::finish() {
        return 0;
    }
    let mask = pending();
    if c_api::installed() == 0 || mask == 0 {
        return 1;
    }
    let Some(rest) = early(tick, mask) else {
        return c_api::fail(CText::of(c"cas"));
    };
    if rest == 0 || c_api::updates() == 0 {
        return 1;
    }
    if c_api::worker_parked() == 0 || !passes_idle() {
        return if c_api::count_install_wait() >= INSTALL_WAITS {
            c_api::fail(CText::of(c"busy"))
        } else {
            1
        };
    }
    if !install(rest) {
        return c_api::fail(CText::of(c"cas"));
    }
    installed(tick);
    1
}

/// Hot join admission runs before the first normal join point. Count either obstruction without waiting.
pub fn admission(tick: u64) -> i32 {
    if !super::super::load_traffic::finish() {
        return 0;
    }
    let mask = pending();
    if mask == 0 {
        return 1;
    }
    if c_api::worker_parked() == 0 {
        PARTS.join_not_parked.bump();
        return 1;
    }
    if !passes_idle() {
        PARTS.join_busy.bump();
        return 1;
    }
    if !install(mask) {
        return c_api::fail(CText::of(c"cas"));
    }
    installed(tick);
    PARTS.join_installs.bump();
    1
}
