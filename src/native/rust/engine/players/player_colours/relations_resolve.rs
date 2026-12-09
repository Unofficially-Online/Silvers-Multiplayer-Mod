//! The target system's relation answer (GetRelationStatus4): an object of the set gets its player's status.
use x4::{Ordering, os};

use super::c_api;
use super::codes_find::code_of;
use super::state::STATE;
use super::types::{Relation, STATUS_BASE};

/// After X4's answer for `component`: an object of the set (status 0..6, UI thread) gets status 6 + code and no
/// faction when the caller's environment holds our entries, else counted as held (pcol_rel4_hook after X4's own).
pub fn relation_rewrite(out: Option<&Relation>, component: u64) {
    let Some(out) = out else {
        return;
    };
    let status = out.status.get();
    if !(0..=STATUS_BASE).contains(&status) {
        return;
    }
    let code = code_of(component);
    if code == 0 || os::thread_id() != c_api::ui_thread() {
        return;
    }
    if STATE.hud_ok.load(Ordering::SeqCst) == 0 {
        STATE.relation_held.fetch_add(1, Ordering::SeqCst);
        return;
    }
    out.status.set(STATUS_BASE + code as i32);
    out.faction.set(c_api::no_faction());
    STATE.relation_hits.fetch_add(1, Ordering::SeqCst);
}
