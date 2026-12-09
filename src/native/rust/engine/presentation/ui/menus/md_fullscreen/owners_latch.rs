//! Each scene's owner, latched from md_media's action hook: the list before X4's action, then every full-screen
//! cutscene the action added belongs to the slot whose cue ran it.
use core::sync::atomic::Ordering::SeqCst;

use x4::Address;
use x4::data::{cutscene, cutscene_manager, std_list};

use super::c_api;
use super::scenes_find::{find, list_start, live, manager};
use super::state::STATE;
use super::types::{LIST_STEPS, SCENES};

/// Before X4's action: the list as it is. True when the mark was taken: the module is live and not inside another
/// action (C: mfs_before).
pub fn before() -> bool {
    let mark = &STATE.mark;
    if !live() || mark.depth.get() != 0 {
        return false;
    }
    mark.depth.set(1);
    mark.count.set(0);
    mark.valid.set(0);
    let Some((sentinel, mut node)) = list_start(manager(), cutscene_manager::CUTSCENES) else {
        return true;
    };
    let mut steps = 0;
    while !node.is_null() && node != sentinel && steps < LIST_STEPS {
        let Some(at) = node.offset(std_list::proposed::NODE_VALUE).read::<Address>() else {
            return true;
        };
        if at.is_null() {
            return true;
        }
        let Some(id) = at.offset(cutscene::ID).read::<i32>() else {
            return true;
        };
        let count = mark.count.get() as usize;
        if count >= SCENES {
            return true; // a list this long is no action's to tell apart: nothing noted
        }
        mark.cutscene.set_at(count, at);
        mark.id.set_at(count, id);
        mark.count.bump();
        let Some(next) = node.read::<Address>() else {
            return true;
        };
        node = next;
        steps += 1;
    }
    mark.valid.set(1);
    true
}

/// After it: every full-screen cutscene it put into the list is `owner`'s (0: everybody's) (C: mfs_after).
pub fn after(marked: bool, owner: u32) {
    let mark = &STATE.mark;
    if !marked {
        return;
    }
    mark.depth.set(0);
    if mark.valid.get() == 0 {
        return;
    }
    let Some((sentinel, mut node)) = list_start(manager(), cutscene_manager::CUTSCENES) else {
        return;
    };
    let mut steps = 0;
    while !node.is_null() && node != sentinel && steps < LIST_STEPS {
        let Some(at) = node.offset(std_list::proposed::NODE_VALUE).read::<Address>() else {
            return;
        };
        if at.is_null() {
            return;
        }
        let Some(id) = at.offset(cutscene::ID).read::<i32>() else {
            return;
        };
        let Some(full) = at.offset(cutscene::FULL_SCREEN).read::<u8>() else {
            return;
        };
        let count = mark.count.get() as usize;
        let known = (0..count).any(|i| mark.cutscene.at(i) == at && mark.id.at(i) == id);
        if !known && full != 0 && find(at).is_none() {
            note(at, id, owner);
        }
        let Some(next) = node.read::<Address>() else {
            return;
        };
        node = next;
        steps += 1;
    }
}

/// A new full-screen cutscene into the table's first free entry, or counted as everybody's when it is full.
fn note(at: Address, id: i32, owner: u32) {
    let free = STATE.scenes.iter().find(|e| e.used.get() == 0);
    STATE.seen.fetch_add(1, SeqCst);
    let Some(e) = free else {
        STATE.full.fetch_add(1, SeqCst); // everybody's, as before
        return;
    };
    e.clear();
    e.cutscene.set(at);
    e.id.set(id);
    e.owner.set(if owner <= c_api::PLAYER_SLOTS { owner } else { 0 });
    e.used.set(1);
    if e.owner.get() != 0 {
        STATE.owned.fetch_add(1, SeqCst);
    }
}
