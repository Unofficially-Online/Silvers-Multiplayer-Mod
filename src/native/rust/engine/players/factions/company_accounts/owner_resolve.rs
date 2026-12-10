//! The owner answers X4 calls through the stub page, on any simulation thread: X4's owner, or X4's player faction
//! when the owner is a player's own faction (the destination cell then names that faction).
use x4::{Address, Ordering};

use super::c_api;
use super::state::STATE;

/// The owner update's and the account hand-over's owner call (cacc_owner): X4's owner, or X4's player faction of
/// the moment when the owner is a player's own; the destination cell set as the stubs need it.
pub fn owner(container: Address) -> Address {
    let owner = c_api::owner_of(container);
    let now = c_api::player_faction_now();
    STATE.asked.fetch_add(1, Ordering::SeqCst);
    STATE.dest.set(now);
    if owner.is_null() || now.is_null() {
        return owner;
    }
    if owner == now {
        STATE.same.fetch_add(1, Ordering::SeqCst);
        return owner;
    }
    if !c_api::is_players_faction(owner) {
        return owner;
    }
    STATE.dest.set(owner);
    STATE.company.fetch_add(1, Ordering::SeqCst);
    now
}

/// The surplus hand-over's owner call (cacc_owner_real): X4's own owner; for a player's own company the faction X4
/// compares with and pays is then the destination cell (the rcx stub loads it).
pub fn owner_real(container: Address) -> Address {
    let owner = owner(container);
    let now = c_api::player_faction_now();
    if owner == now && STATE.dest.get() != now { STATE.dest.get() } else { owner }
}
