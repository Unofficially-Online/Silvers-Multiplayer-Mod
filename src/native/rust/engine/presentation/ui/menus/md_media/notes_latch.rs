//! X4's calls through our hooks: PlayCutsceneAction's execute (its vtable slot), the action's call of the
//! Notification's constructor and a conversation's add. The notification made is latched and its picture starts.
use core::sync::atomic::Ordering::SeqCst;

use x4::Address;

use super::c_api;
use super::pictures_apply::begin;
use super::pictures_find::live;
use super::state::STATE;

/// Cutscenes::PlayCutsceneAction's execute: X4's, with md_fullscreen's mark around it, then the picture of the
/// notification it made (C: mdv_action).
pub fn action(node: Address, exec: Address, frame: Address) {
    if !live() {
        c_api::action(node, exec, frame);
        return;
    }
    let outer = STATE.made.get();
    STATE.made.set(Address::NULL);
    STATE.actions.fetch_add(1, SeqCst);
    let marked = c_api::fullscreen_before();
    c_api::action(node, exec, frame);
    c_api::fullscreen_after(marked, c_api::show_slot());
    let made = STATE.made.get();
    STATE.made.set(outer);
    if !made.is_null() {
        begin(made, c_api::show_slot());
    }
}

/// A conversation's call of the add (header, talk): X4's add, then its picture starts as an action's does, owned
/// by the conversation's owner or else the mission's (C: mdv_conv_add).
pub fn conv_add(note: Address, person: Address, third: Address, fourth: usize, fifth: usize) {
    c_api::add(note, person, third, fourth, fifth);
    if !live() || note.is_null() {
        return;
    }
    let owner = c_api::conversation_owner();
    STATE.conv_adds.fetch_add(1, SeqCst);
    begin(note, if owner != 0 { owner } else { c_api::show_slot() });
}

/// The action's call of the Notification's constructor: X4's, and the notification it made is latched (C:
/// mdv_make).
pub fn make(owner_object: Address) -> Address {
    let made = c_api::make(owner_object);
    if live() {
        STATE.made.set(made);
    }
    made
}
