//! The answer on the speak timer's mute site (its CAS), the answer itself, and an owned MD frame's answer for its
//! length.
use x4::CText;

use super::c_api;
use super::state::STATE;

/// The site to this answer; false when the CAS found neither value (the speak timer's failure) (C: spl_site).
pub fn site(mute: i32) -> bool {
    let answer = &STATE.answer;
    if mute == answer.site_muted.get() {
        return true;
    }
    if !c_api::mute_site_swap(mute) {
        answer.stage.set(CText::of(c"cas"));
        c_api::speak_timer_failed(CText::of(c"mute_site"));
        return false;
    }
    answer.site_muted.set(mute);
    answer.toggles.bump();
    true
}

/// The answer; without the lazy site the site with it at once (C: spl_set).
pub fn set(mute: i32) -> bool {
    let answer = &STATE.answer;
    if mute == answer.muted.get() {
        return true;
    }
    if answer.lazy.get() == 0 && !site(mute) {
        return false;
    }
    answer.muted.set(mute);
    answer.flips.bump();
    true
}

/// An MD frame of a cue slot `k` owns starts (simulation's thread): the lines it starts are slot k's
/// (C: spl_owner_enter).
pub fn owner_enter(k: u32) {
    let answer = &STATE.answer;
    if answer.armed.get() == 0 || !x4::gate::active() || !(1..=c_api::SLOTS).contains(&k) {
        return;
    }
    let depth = answer.owner_depth.get();
    answer.owner_depth.set(depth.wrapping_add(1));
    if depth != 0 {
        return; // a frame inside a frame of the same scope: the outermost decides
    }
    answer.owner_before.set(answer.muted.get());
    answer.owner_frames.bump();
    let mute = c_api::catching_up() || c_api::own_slot() != k;
    if mute {
        answer.owner_muted.bump();
    } else {
        answer.owner_played.bump();
    }
    set(i32::from(mute));
}

/// ...and ends: the step's answer is back; lazily the site only after a line started in it (C: spl_owner_leave).
pub fn owner_leave() {
    let answer = &STATE.answer;
    let depth = answer.owner_depth.get();
    if depth == 0 {
        return;
    }
    answer.owner_depth.set(depth - 1);
    if depth - 1 != 0 {
        return;
    }
    if answer.armed.get() != 0 {
        set(answer.owner_before.get());
        if answer.lazy.get() != 0 {
            site(answer.muted.get());
        }
    }
}
