//! Scripts owned by name (gate.mpp_first): a stock script named before the first tick is one slot's as a claimed
//! cue is. A script found named, or not, is remembered by its address: scripts live as long as the game.
use x4::Address;

use super::c_api::{self, NAME_BYTES};
use super::owners_find;
use super::state::{STATE, count};
use super::types::{FIRST, FIRST_SEEN, SLOTS_U32};

/// Name `script` for slot k, with `tree` every frame of it the root of a place tree of slot k; false when the
/// name is refused, given to another slot or flag, or the list is full (mpp_first_add_slot_tree).
pub fn add_slot_tree(script: Option<&[u8]>, k: u32, tree: bool) -> bool {
    let name = script.unwrap_or_default();
    if name.is_empty() || name.len() >= NAME_BYTES || !(1..=SLOTS_U32).contains(&k) {
        return false;
    }
    let key = c_api::key_of(name);
    let count = STATE.first_count.get() as usize;
    if let Some(i) = (0..count).find(|&i| STATE.first.at(i) == key) {
        // one slot per script
        return u32::from(STATE.first_slot.at(i)) == k && STATE.first_tree.at(i) == u8::from(tree);
    }
    if count == FIRST {
        return false;
    }
    // a script seen before it was named is asked again
    STATE.first_not.fill(0);
    STATE.first_slot.set_at(count, k as u8);
    STATE.first_tree.set_at(count, u8::from(tree));
    STATE.first.set_at(count, key);
    STATE.first_count.bump();
    if tree {
        STATE.first_trees.bump();
    }
    true
}

/// The slot whose named script this cue (an instance or a static cue) is of, 0 none, and whether that name came
/// with the tree flag (mpp_script_first).
pub fn script_first(cue_at: Address) -> (i32, bool) {
    if STATE.first_count.get() == 0 || cue_at.is_null() {
        return (0, false);
    }
    let script = match owners_find::script_of(cue_at) {
        Some(script) if script != 0 => script as usize,
        _ => return (0, false),
    };
    if let Some(i) = (0..FIRST).find(|&i| STATE.first_scripts.at(i) == script) {
        count(&STATE.counts.first_kept);
        return (i32::from(STATE.first_script_slot.at(i)), STATE.first_script_tree.at(i) != 0);
    }
    let seen = (script >> 4) % FIRST_SEEN;
    if STATE.first_not.at(seen) == script {
        return (0, false);
    }
    let mut name = [0u8; NAME_BYTES];
    let n = owners_find::script_name(script as u64, &mut name);
    if n <= 0 {
        return (0, false);
    }
    let key = c_api::key_of(&name[..n as usize]);
    let count_named = STATE.first_count.get() as usize;
    if let Some(i) = (0..count_named).find(|&i| STATE.first.at(i) == key) {
        if let Some(j) = (0..FIRST).find(|&j| STATE.first_scripts.at(j) == 0) {
            STATE.first_scripts.set_at(j, script);
            STATE.first_script_slot.set_at(j, STATE.first_slot.at(i));
            STATE.first_script_tree.set_at(j, STATE.first_tree.at(i));
        }
        count(&STATE.counts.first_kept);
        return (i32::from(STATE.first_slot.at(i)), STATE.first_tree.at(i) != 0);
    }
    STATE.first_not.set_at(seen, script);
    (0, false)
}
