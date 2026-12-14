//! The calls after an owner question: a pending slot's player takes the universe's player's place (the event's
//! source, the item question, the finished research's add). SIMULATION-AFFECTING: research credited, events posted.
use x4::{Address, Ordering};

use super::c_api::{self, AddFn, KnowsFn, PostFn};
use super::libraries_apply::{close, open_for};
use super::state::STATE;

/// The pending slot, once; 0 none (rsch_take).
fn take() -> u32 {
    let k = STATE.pending.get();
    STATE.pending.set(0);
    if k != 0 && !c_api::player(k).is_null() { k } else { 0 }
}

/// A production event: the pending slot's player is its source (rsch_use_post).
pub fn use_post(post: PostFn, source: Address, event: Address, time: f64, immediate: u8) -> u64 {
    let k = take();
    let mut source = source;
    if k != 0 {
        source = c_api::player(k);
        STATE.told.fetch_add(1, Ordering::SeqCst);
    }
    c_api::post_call(post, source, event, time, immediate)
}

/// The question about an item: asked of the player that holds the slot's library now (rsch_use_knows).
pub fn use_knows(knows: KnowsFn, player: Address, key: Address) -> u64 {
    let k = take();
    let mut player = player;
    if k != 0 {
        player = if STATE.open.get() == k { c_api::player(1) } else { c_api::player(k) };
        STATE.asked.fetch_add(1, Ordering::SeqCst);
    }
    c_api::knows_call(knows, player, key)
}

/// A finished research: added on the slot's player with its own library in it, inside its scope where one opens
/// (rsch_finish_add).
pub fn finish_add(add: AddFn, player: Address, ware: Address, times: [f64; 3]) {
    let k = take();
    if k == 0 {
        c_api::add_call(add, player, ware, times);
        return;
    }
    let reopen = STATE.open.get() == k;
    if reopen {
        close(k); // its library goes back to slot k's player for the add
    }
    // never inside a call's or a menu's scope
    let scoped = !reopen && STATE.open.get() == 0 && c_api::scope_enter(k);
    if !scoped {
        STATE.unscoped.fetch_add(1, Ordering::SeqCst);
    }
    c_api::add_call(add, c_api::player(k), ware, times);
    if scoped {
        c_api::scope_leave(k);
    }
    if reopen && !open_for(k) {
        STATE.lost.fetch_add(1, Ordering::SeqCst);
    }
    STATE.last_slot.set(k);
    c_api::write_last_ware(ware);
    STATE.credited.fetch_add(1, Ordering::SeqCst);
}
