//! The posts: the player path's AttackedComponentEvent (0x5201ba) and vfunc126's player-owned attack (0x6d0cd4),
//! told to a slot's player in its scope before X4's own post.
use x4::{Address, Ordering, data};

use super::c_api::{self, PLAYER_SLOTS};
use super::controller_find::ship_runtime;
use super::state::STATE;

/// One post as X4 makes it: the source, the event, the time, the immediate flag.
#[derive(Clone, Copy)]
pub struct Post {
    /// The event source (the player the event is posted on).
    pub source: Address,
    /// The event.
    pub event: Address,
    /// The game time.
    pub time: f64,
    /// Deliver at once.
    pub immediate: u8,
}

/// The slot 2..N whose player is `source`, 0 none.
fn slot_of_player(source: Address) -> u32 {
    if source.is_null() {
        return 0;
    }
    (2..=PLAYER_SLOTS as u32).find(|&slot| c_api::slot_player(slot) == source).unwrap_or(0)
}

/// Slot `slot`'s scripts hear the event with the slot's faction as the player faction (a test's stand-in, or
/// pilot_death's forward in its scope).
fn tell(slot: u32, post: &Post, test: Option<c_api::ToldFn>) {
    let faction = c_api::faction_enter(slot) != 0;
    match test {
        Some(told) => c_api::call_told(told, slot, post.event, post.time),
        None => c_api::forward(slot, post.event, post.time),
    }
    STATE.counts.told.fetch_add(1, Ordering::SeqCst);
    if faction {
        c_api::faction_leave(slot);
        STATE.counts.faction.fetch_add(1, Ordering::SeqCst);
    }
}

/// The player path's post: slot k's player's scripts hear it first inside slot k's scope, then X4's post on the
/// source (patk_post).
pub fn post(post: &Post) {
    let slot = slot_of_player(post.source);
    let mut entered = false;
    let test = STATE.tests.told.get();
    if slot != 0 && test.is_some() {
        tell(slot, post, test);
    } else if slot != 0 {
        entered = if c_api::scope_slot() == slot { false } else { c_api::slot_enter(slot) != 0 };
        if c_api::scope_slot() == slot {
            tell(slot, post, None);
        } else {
            STATE.counts.unscoped.fetch_add(1, Ordering::SeqCst);
        }
    }
    c_api::call_x4_post(post);
    if entered {
        let _ = c_api::slot_leave(slot);
    }
}

/// vfunc126's post: on the attacking slot's player when the attacker is its ship, on a company's player for
/// another ship of its company, else X4's post (patk_owner_post).
pub fn owner_post(post_in: &Post) {
    let company = c_api::owner_slot();
    c_api::set_owner_slot(0);
    STATE.counts.owner_calls.fetch_add(1, Ordering::SeqCst);
    let mut id = 0u64;
    if !post_in.event.is_null()
        && let Some(read) =
            post_in.event.offset(data::attacked_event::OWNED_ATTACKED_EVENT_ATTACKER_ID).read::<u64>()
    {
        id = read;
        if id != 0 {
            STATE.counts.owner_last.swap(id as i64, Ordering::SeqCst);
        }
    }
    let slot = if id == 0 {
        0
    } else {
        (2..=PLAYER_SLOTS as u32).find(|&slot| ship_runtime(slot) == id).unwrap_or(0)
    };
    if slot != 0 {
        STATE.counts.owner_posts.fetch_add(1, Ordering::SeqCst);
        post(&Post { source: c_api::slot_player(slot), ..*post_in });
        return;
    }
    // Another ship of slot k's own company: on its player, as player 1's fleet's goes to player 1.
    if company != 0 && !c_api::slot_player(company).is_null() {
        STATE.counts.fleet_posts.fetch_add(1, Ordering::SeqCst);
        post(&Post { source: c_api::slot_player(company), ..*post_in });
        return;
    }
    c_api::call_x4_post(post_in);
}
