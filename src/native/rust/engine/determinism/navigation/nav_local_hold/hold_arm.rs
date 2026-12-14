//! Arming the hold (C's nlh_arm), the probe's rows (C's nlh_take_rows) and the walk's direct call of X4's
//! refresh (C's nrw_walk_refresh).
use x4::{Address, CText, Ordering};

use super::entry_switch::install;
use super::phases_find::phase;
use super::state::STATE;
use super::types::{Scope, TRAMPOLINE};

/// gate.nav_local_hold(): the hold on (UI thread, before the first admitted frame), the hook installed;
/// again: true, no change.
pub fn arm() -> bool {
    let hold = &STATE.hold;
    if hold.on.load(Ordering::Relaxed) != 0 {
        return true;
    }
    if !x4::gate::active()
        || x4::gate::tick() != 0
        || (x4::gate::boot_mode() != 0 && x4::gate::boot_phase() != 0)
        || !x4::gate::on_frame_thread()
    {
        hold.stage.set(CText::of(c"state"));
        return false;
    }
    for count in [&hold.held, &hold.ticks, &hold.tick_last] {
        count.set(0);
    }
    for count in [&hold.first_tick, &hold.first_owner, &hold.last_owner] {
        count.set(0);
    }
    hold.pairs.set(0);
    hold.scopes.fill(0);
    if !install() {
        hold.stage.set(STATE.hook.stage.get());
        return false;
    }
    hold.on.swap(1, Ordering::SeqCst);
    hold.stage.set(CText::of(c"armed"));
    true
}

/// The hold's rows since the last call, one a line, into `out` (none when they do not fit), then cleared.
pub fn take_rows(out: &mut [u8]) -> usize {
    let hold = &STATE.hold;
    let used = hold.text_used.get();
    let n = if used <= out.len() { used } else { 0 };
    if n != 0 {
        hold.text.with_mut(|text| {
            for (to, &from) in out[..n].iter_mut().zip(&text[..n]) {
                *to = from as u8;
            }
        });
    }
    hold.text_used.set(0);
    n
}

/// The path determinism walk's refresh: the trampoline into X4's original while the hook would run the walk's
/// calls unchanged (installed for the hold alone, no watch window, no hold phase); NULL: call the entry.
pub fn walk_refresh() -> Address {
    let hook = &STATE.hook;
    let page = hook.page.get();
    if !hook.installed.is_set() || page.is_null() || STATE.watch.watching.load(Ordering::Relaxed) != 0 {
        return Address::NULL;
    }
    if STATE.hold.on.load(Ordering::Relaxed) != 0 && phase() != Scope::NONE {
        return Address::NULL;
    }
    page.offset(TRAMPOLINE)
}
