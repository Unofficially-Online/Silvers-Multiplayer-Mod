//! The slot rules of a claimed call (C's uibuild_inventory_claim, uibuild_slot_refusal, uibuild_other_ship): at the
//! capture a refused call never enters a batch; at the apply every client skips the same record for the same rule.
use x4::CText;

use super::c_api::{self, Claim};
use super::state::STATE;
use super::types::{ARGS, SLOTS_INVENTORY, SLOTS_INVENTORY_ARG};

/// `claim` with argument `argument` takes from or gives to the player's inventory (a paint mod only when its
/// argument's low byte says so).
pub fn inventory_claim(claim: &Claim, argument: u64) -> bool {
    claim.slots == SLOTS_INVENTORY || (claim.slots == SLOTS_INVENTORY_ARG && argument & 0xff != 0)
}

/// `claim` is refused for slot `slot` with argument `argument`: true, its why into `why` (written only then).
pub fn slot_refusal(claim: &Claim, slot: u32, argument: u64, why: &mut CText) -> bool {
    // factions mode, slots 2+: only the construction claims, and only with the trade family's faction scope
    if slot >= 2 && STATE.factions.get() != 0 && !(c_api::claim_scoped(claim) && c_api::trade_wanted() != 0) {
        *why = CText::of(c"factions");
        return true;
    }
    // an inventory claim of slots 2+ needs the slot's own scope (mission_owners armed)
    if slot >= 2 && inventory_claim(claim, argument) && c_api::own_armed() == 0 {
        *why = CText::of(c"inventory");
        return true;
    }
    false
}

// Coop crew claims (c_shared.h's crew names): refused only on a ship another player holds a post on now
// (uirep_ship_held_other); factions mode: also on another player's ship.
/// A component argument (I, i) of `claim` in `a` is another player's ship as slot `slot` sees it (ui_replay's
/// uirep_other_slot_ship): never this player's to rename, crew, sell, store, upgrade or mod.
pub fn other_ship(claim: &Claim, a: &[u64; ARGS], slot: u32) -> bool {
    let spec = claim.spec.bytes().expect("uibuild_claim spec");
    let crew = c_api::claim_crew(claim);
    spec.iter().take(ARGS).zip(a).any(|(&letter, &argument)| {
        if !matches!(letter, b'I' | b'i') || argument == 0 {
            return false;
        }
        let other = c_api::other_slot_ship(argument, slot) != 0;
        if crew {
            c_api::ship_held_other(argument, slot) != 0 || (STATE.factions.get() != 0 && other)
        } else {
            other
        }
    })
}
