//! The check before a slot's Move, in its scope: its crowd agent index names its own agent where it stands, or the
//! stale agent is taken out of its old crowd as ConnectTo would and the index becomes -1 (X4's Move asks again).
use x4::Address;
use x4::data::{component, crowd_agent, entity};
use x4::guard::{self, Filter};

use super::c_api;
use super::helpers_find::{crowd_agents, helper_of, owns};
use super::state::STATE;
use super::types::LAST_SLOT;

/// The walkable the player stands in and its nav helper, guarded as C guards them; None on a fault.
fn walkable_and_helper(player_object: Address) -> Option<(Address, Address)> {
    guard::catch(Filter::AccessViolation, || {
        let mut walk = Address::NULL;
        let out = c_api::walkable(player_object, &mut walk);
        let walk = if out.is_null() { Address::NULL } else { out.load_plain::<Address>() };
        let helper = if walk.is_null() { Address::NULL } else { c_api::helper(walk) };
        (walk, helper)
    })
    .ok()
}

/// The agent at `index` of the helper's crowd is another entity's (active, a different ID) (the foreign count).
fn foreign(helper: Address, index: i32, id: u64) -> bool {
    let Some((count, agents)) = crowd_agents(helper) else {
        return false;
    };
    if index >= count {
        return false;
    }
    let agent = agents.offset(index as usize * crowd_agent::proposed::SIZE as usize);
    agent.offset(crowd_agent::proposed::ACTIVE).read::<u8>().is_some_and(|active| active != 0)
        && matches!(agent.offset(crowd_agent::proposed::USER_DATA).read::<u64>(), Some(owner) if owner != id)
}

/// ConnectTo's part: the agent taken out of the crowd it was added to, when it is still the entity's there.
fn remove_from_old(old_walk: u64, index: i32, id: u64) {
    let old = helper_of(old_walk);
    if old.is_null() || !owns(old, index, id) {
        return;
    }
    let mut found = Address::NULL;
    let removed = guard::catch(Filter::AccessViolation, || {
        c_api::remove(old, &mut found, index);
        c_api::count_removed();
    });
    if removed.is_err() {
        c_api::count_faults();
    }
}

/// Before slot k's Move, in its scope: its index names its own agent where it stands, or -1 (pfagent_check).
pub fn check(k: u32, player_object: Address) {
    if c_api::installed() == 0 || !(2..=LAST_SLOT).contains(&k) || player_object.is_null() {
        return;
    }
    if c_api::slot_player(k) != player_object {
        return;
    }
    let index_at = player_object.offset(entity::CROWD_AGENT_INDEX);
    let Some(index) = index_at.read::<i32>() else {
        return;
    };
    let Some(id) = player_object.offset(component::RUNTIME_ID.offset).read::<u64>() else {
        return;
    };
    let place = &STATE.places[k as usize];
    if index < 0 {
        place.known.set(0);
        return;
    }
    c_api::count_checks();
    let Some((walk, helper)) = walkable_and_helper(player_object) else {
        c_api::count_faults();
        return;
    };
    let mut walk_id = 0;
    if !walk.is_null() {
        match walk.offset(component::RUNTIME_ID.offset).read::<u64>() {
            Some(read) => walk_id = read,
            None => return,
        }
    }
    if !helper.is_null() && owns(helper, index, id) {
        place.walk.set(walk_id);
        place.index.set(index);
        place.known.set(1);
        c_api::count_kept();
        return;
    }
    c_api::count_stale();
    if helper.is_null() {
        c_api::count_none();
    } else if foreign(helper, index, id) {
        c_api::count_foreign();
    }
    if place.known.get() != 0 && place.index.get() == index && place.walk.get() != walk_id {
        remove_from_old(place.walk.get(), index, id);
    }
    place.known.set(0);
    index_at.store_plain::<i32>(-1); // X4's Move asks for one where it stands (vfunc 938)
}
