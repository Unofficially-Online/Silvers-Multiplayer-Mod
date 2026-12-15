//! Deliver scan transitions to the local HUD only. The pinned event dispatch and presentation
//! scope are shared with the C gate in x4/ui/scan_hud.h.
use x4::data::player;
use x4::{Address, CText, Row};

use super::c_api;

/// Index of the HUD listener for a new scan target (SCM_HUD_STARTED).
const STARTED: u32 = 0;
/// Index for a scan completed by the simulation step (SCM_HUD_FINISHED).
const FINISHED: u32 = 1;
/// Index for a target cleared without a completed scan (SCM_HUD_ABORTED).
const ABORTED: u32 = 2;

/// A declined HUD hook leaves the deep scan running.
pub fn arm() {
    c_api::hud_reset_c();
    if c_api::hud_wanted_c() == 0 {
        c_api::hud_reason_c(CText::of(c"off"));
    } else if !c_api::scan_on() {
        c_api::hud_reason_c(CText::of(c"needs_scan"));
    } else if c_api::hud_install_c() != 0 {
        c_api::hud_enable_c();
        c_api::level_reset_c();
        if c_api::level_install_c() == 0 {
            c_api::hud_reason_c(CText::of(c"levels"));
        }
    }
}

/// The result of a scan can add information to the HUD, never hide a higher level.
fn discovery(prior: i32, own: i32) -> i32 {
    prior.max(own)
}

/// Count the presentation query and whether this player's scan raised the displayed level.
pub fn result(prior: i32, own: i32) -> i32 {
    c_api::level_ask_c();
    let shown = discovery(prior, own);
    if shown > prior {
        c_api::level_raise_c();
    }
    shown
}

/// Changing to a different target emits a single start even if a scan was in progress.
fn transition(previous: usize, next: usize, finished: bool) -> Option<u32> {
    if previous == next {
        None
    } else if next != 0 {
        Some(STARTED)
    } else if finished {
        Some(FINISHED)
    } else {
        Some(ABORTED)
    }
}

/// Consume the finish marker once, even when this frame belongs to another client.
pub fn edges(k: u32, own: Address, ship: Address, now: f64) {
    let finished = c_api::hud_finished_c(own) != 0;
    c_api::hud_finish_c(Address::new(0));
    if c_api::hud_on_c() == 0 || !(2..=c_api::PLAYER_SLOTS).contains(&k) || k != c_api::hud_slot_c() {
        return;
    }
    let mut target = 0;
    if !own.is_null() {
        target = own.offset(player::SCAN_TARGET).read::<usize>().unwrap_or(0);
    }
    if let Some(kind) = transition(c_api::hud_target_c().value(), target, finished) {
        c_api::hud_deliver_c(kind, ship, Address::new(target), now);
        c_api::hud_set_target_c(Address::new(target));
    }
}

/// Match the counters and separators in the gate's SCAN_MODE row.
pub fn status(row: &mut Row) {
    row.int("hud", c_api::hud_on_c());
    row.append_text("/");
    row.append_int(c_api::hud_installed_c());
    row.append_text("/");
    row.append_i64(c_api::hud_kept_c());
    for kind in [STARTED, FINISHED, ABORTED] {
        row.append_text(if kind == STARTED { "/" } else { ":" });
        row.append_i64(c_api::hud_delivered_c(kind));
    }
    row.append_text("/");
    row.append_i64(c_api::hud_presented_c());
    row.append_text("/");
    row.append_i64(c_api::hud_faults_c());
    row.ctext("hud_why", c_api::hud_why_c());
    row.int("levels", c_api::level_installed_c());
    row.append_text("/");
    row.append_i64(c_api::level_asks_c());
    row.append_text("/");
    row.append_i64(c_api::level_raised_c());
}

/// Target transitions and displayed knowledge, independent of the game image.
#[cfg(test)]
mod tests {
    use super::{ABORTED, FINISHED, STARTED, discovery, transition};

    /// A missing or lower scan result must keep the previously displayed discovery level.
    #[test]
    fn displayed_level_preserves_prior_knowledge() {
        assert_eq!(discovery(1, 3), 3);
        assert_eq!(discovery(1, -1), 1);
        assert_eq!(discovery(6, 6), 6);
    }

    /// Finishing and aborting both clear the target, while switching targets starts a new scan.
    #[test]
    fn edges_follow_the_scanned_target_and_finish_marker() {
        assert_eq!(transition(0, 0, true), None);
        assert_eq!(transition(0, 1, false), Some(STARTED));
        assert_eq!(transition(1, 1, false), None);
        assert_eq!(transition(1, 2, true), Some(STARTED));
        assert_eq!(transition(2, 0, true), Some(FINISHED));
        assert_eq!(transition(2, 0, false), Some(ABORTED));
    }
}
