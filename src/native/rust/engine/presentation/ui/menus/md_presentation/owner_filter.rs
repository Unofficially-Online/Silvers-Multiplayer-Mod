//! One wrapped action's call: the open_menu rule (a running conversation's cancel decided alike on every client),
//! the owner rule (another player's cue: skipped here), the help rule (a frame nobody owns: one client), else X4's.
use core::sync::atomic::Ordering;

use x4::data::script_node;
use x4::{Address, gate};

use super::c_api;
use super::state::STATE;
use super::types::{HELP_LAST, OPEN_MENU};

/// The rules may decide now: armed, a session runs, on the frame thread.
fn deciding() -> bool {
    STATE.armed.get() != 0 && gate::active() && gate::on_frame_thread()
}

/// This call is inside an MD frame of a cue another player owns (C: mdp_foreign).
fn foreign() -> bool {
    if !deciding() {
        return false;
    }
    let owner = c_api::show_slot();
    owner != 0 && owner != c_api::own_slot()
}

/// Whose client shows the help of a frame nobody owns: the slot whose call scope is open, else slot 1 (C:
/// mdp_help_owner).
fn help_owner() -> u32 {
    let scope = c_api::scope_slot();
    if (1..=c_api::PLAYER_SLOTS).contains(&scope) { scope } else { 1 }
}

/// The conversation manager open_menu would cancel for `node`, or none (the menu by name's branch, as pilot_death
/// takes it) (C: mdp_menu_cancels).
fn menu_cancels(node: Address) -> Address {
    match node.offset(script_node::proposed::TYPE).read::<u32>() {
        Some(kind) if kind != script_node::proposed::TYPE_CONVERSATION_MENU => c_api::conversation_running(),
        _ => Address::new(0),
    }
}

/// Count a skip of row `i`; false (the action does not run).
fn skip(i: usize) -> bool {
    STATE.skips[i].fetch_add(1, Ordering::SeqCst);
    false
}

/// Whether action `i`'s call on `node` runs X4's own function here; counted (C: mdp_run's rules).
pub fn keep(i: usize, node: Address) -> bool {
    if i == OPEN_MENU && STATE.menu_on.get() != 0 && deciding() {
        let owner_of_cue = c_api::show_slot();
        let manager = if owner_of_cue != 0 { menu_cancels(node) } else { Address::new(0) };
        if !manager.is_null() {
            // C asks the conversation's owner twice when it has one
            let owner = if c_api::conversation_owner() != 0 { c_api::conversation_owner() } else { 1 };
            if owner != owner_of_cue {
                STATE.menu_kept.fetch_add(1, Ordering::SeqCst);
                return skip(i);
            }
            if owner_of_cue != c_api::own_slot() {
                c_api::conversation_cancel(manager);
                STATE.menu_cancelled.fetch_add(1, Ordering::SeqCst);
                return skip(i);
            }
        }
    }
    if foreign() {
        return skip(i);
    }
    if i <= HELP_LAST
        && STATE.help_on.get() != 0
        && deciding()
        && c_api::show_slot() == 0
        && help_owner() != c_api::own_slot()
    {
        STATE.help_held.fetch_add(1, Ordering::SeqCst);
        return skip(i);
    }
    STATE.runs.fetch_add(1, Ordering::SeqCst);
    true
}
