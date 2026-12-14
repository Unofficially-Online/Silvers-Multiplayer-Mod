//! Own companies: ClaimShipAction's Claim (0xbbe38d, and the pilot= path at 0xbbe301) for X4's player faction by
//! slot k's player entity is a claim for slot k's own company, inside slot k's faction scope.
use x4::{Address, Ordering};

use super::c_api::{self, PLAYER_SLOTS};
use super::state::STATE;

/// The ship's Claim(pilot, faction), the faction made the pilot's slot's own company when it is X4's player
/// faction (patk_claim).
pub fn claim(ship: Address, pilot: Address, faction: Address) -> u64 {
    let slot = if pilot.is_null() {
        0
    } else {
        (2..=PLAYER_SLOTS as u32).find(|&slot| c_api::slot_player(slot) == pilot).unwrap_or(0)
    };
    let player = c_api::true_player();
    let own = if slot != 0 && !faction.is_null() && faction == player {
        c_api::slot_faction(slot)
    } else {
        Address::NULL
    };
    let mut faction = faction;
    let mut scope = false;
    if !own.is_null() && own != player {
        faction = own;
        scope = c_api::faction_enter(slot) != 0;
        STATE.counts.claims[slot as usize].fetch_add(1, Ordering::SeqCst);
    }
    let answer = c_api::call_claim(ship, pilot, faction);
    if scope {
        c_api::faction_leave(slot);
    }
    answer
}
