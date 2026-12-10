//! Own companies: FactionRelationAction's two calls (add and set) with player 1's faction on either side made
//! the own company of the slot whose faction scope is open.
use x4::{Address, Ordering};

use super::c_api::{self, PLAYER_SLOTS};
use super::state::STATE;

/// One side of a relation call: the open slot's own company for player 1's saved faction inside its faction
/// scope; outside every scope player 1's own are counted (patk_rel_side).
fn side(faction: Address) -> Address {
    let slot = c_api::faction_open();
    if (2..=PLAYER_SLOTS as u32).contains(&slot) && !faction.is_null() && faction == c_api::faction_saved() {
        let put = c_api::faction_put();
        if !put.is_null() {
            STATE.counts.relations[slot as usize].fetch_add(1, Ordering::SeqCst);
            return put;
        }
    }
    if slot == 0 && !faction.is_null() && faction == c_api::true_player() {
        STATE.counts.relations[1].fetch_add(1, Ordering::SeqCst); // player 1's own
    }
    faction
}

/// add_faction_relation(faction, other, value, reason) with both sides resolved (patk_rel_add).
pub fn rel_add(faction: Address, other: Address, value: f32, reason: i32) -> u64 {
    let faction = side(faction);
    let other = side(other);
    c_api::call_rel_add(faction, other, value, reason)
}

/// set_faction_relation(faction, other, value, reason, flag) with both sides resolved (patk_rel_set).
pub fn rel_set(faction: Address, other: Address, value: f32, reason: i32, flag: u8) -> u64 {
    let faction = side(faction);
    let other = side(other);
    c_api::call_rel_set(faction, other, value, reason, flag)
}
