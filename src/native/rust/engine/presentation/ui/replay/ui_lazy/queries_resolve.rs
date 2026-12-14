//! The decision for each call of a lazy update (ul_ui_query): a UI query in an admitted frame that 'block' and
//! 'key' skip, or a call that runs natively. Every UI query is a row, and so is every call in the row window;
//! the simulation's own calls are counted by call site.
use x4::{Address, os};

use super::c_api;
use super::callers_count::count_caller;
use super::sites_find::is_display_site;
use super::state::{STATE, bump};
use super::types::{BOOT_PHASE_FRAMES, CHAIN, FORCE_BYTE, MODE_BLOCK, TARGET_BUILD, TARGET_CARGO};
use crate::presentation::ui::replay::ui_replay::ui_scope::{self, Fence};

/// 1 for a UI query that is skipped; 0: run natively (C's order of reads, counters and rows).
pub fn resolve_query(target: u32, container: Address, a1: u64, a2: u64) -> bool {
    let mode = STATE.mode.get();
    if mode == 0 || !(c_api::active() != 0 && c_api::boot_phase() == BOOT_PHASE_FRAMES) {
        return false;
    }
    let to = STATE.window_to.get();
    // C reads stats.issued once per comparison
    let window =
        to != 0 && c_api::issued() >= STATE.window_from.get() && c_api::issued() <= STATE.window_to.get();
    let t = target as usize;
    if os::thread_id() != c_api::ui_thread() {
        bump(&STATE.other[t]);
        if window {
            let mut off = [0u32; CHAIN];
            c_api::from_lua(&mut off);
            c_api::record(target, container, &off, false, false, a1, a2, c_api::state_of(target, container));
        }
        return false;
    }
    let mut chain = [0u32; CHAIN];
    // Even a scoped call needs its image chain for display callers, per-site counts and UI_LAZY_ROW.
    let stack = c_api::from_lua(&mut chain);
    let lua = ui_scope::decide(Fence::Lazy, || stack, |inside| inside);
    if !lua && is_display_site(&chain) {
        let skip = STATE.mode.get() >= MODE_BLOCK;
        if skip {
            STATE.display_blocked.bump();
        } else {
            STATE.display_passed.bump();
        }
        if window {
            c_api::record(target, container, &chain, skip, false, a1, a2, c_api::state_of(target, container));
        }
        return skip;
    }
    if !lua {
        STATE.sim.bump_at(t);
        count_caller(target, &chain);
        if window {
            c_api::record(
                target,
                container,
                &chain,
                false,
                false,
                a1,
                a2,
                c_api::state_of(target, container),
            );
        }
        return false;
    }
    // A replayed call that forces the update, or reaches a container's builds, is a simulation step.
    if ((target == TARGET_CARGO && a2 & FORCE_BYTE != 0) || target == TARGET_BUILD) && c_api::replaying() != 0
    {
        STATE.replayed.bump();
        if window {
            c_api::record(target, container, &chain, false, true, a1, a2, c_api::state_of(target, container));
        }
        return false;
    }
    STATE.lua.bump_at(t);
    let block = STATE.mode.get() >= MODE_BLOCK;
    if block {
        STATE.blocked.bump();
    }
    c_api::record(target, container, &chain, block, true, a1, a2, c_api::state_of(target, container));
    block
}
