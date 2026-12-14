//! Finding a walkable's crowd: the nav helper of an object by its runtime ID, as X4's 0x75b300 finds it, and
//! whether a crowd's agent at an index is the entity's.
use x4::Address;
use x4::data::{crowd, crowd_agent, map_node, nav_helper, nav_mesh_cache};
use x4::sync::X4Lock;

use super::state::STATE;
use super::types::{AGENTS_LIMIT, MAP_DEPTH};

/// A pointer read where C reads 8 bytes with read_local; None when unreadable.
fn read_pointer(address: Address) -> Option<Address> {
    address.read::<Address>()
}

/// The walk down the helpers map from `head` to the first node whose key is not below `id`, and that node's helper
/// when its key is `id`: (ok, the node or head, the helper or null), read guarded (pfagent_helper_of's locked part).
fn walk_map(head: Address, id: u64) -> (bool, Address, Address) {
    let mut best = head;
    let mut helper = Address::NULL;
    let mut ok = true;
    let mut at = Address::NULL;
    // the root is at the head node's +8
    match read_pointer(head.offset(map_node::proposed::LEFT)) {
        Some(root) => at = root,
        None => ok = false,
    }
    let mut depth = 0;
    while ok && !at.is_null() {
        let key = if depth >= MAP_DEPTH { None } else { at.offset(map_node::proposed::KEY).read::<u64>() };
        let Some(key) = key else {
            ok = false;
            break;
        };
        let next = if key < id {
            read_pointer(at.offset(map_node::proposed::RIGHT))
        } else {
            best = at;
            read_pointer(at.offset(map_node::proposed::LEFT))
        };
        ok = next.is_some();
        at = next.unwrap_or(Address::NULL);
        depth += 1;
    }
    if ok && best != head {
        let found = best.offset(map_node::proposed::KEY).read::<u64>() == Some(id);
        helper = if found {
            read_pointer(best.offset(map_node::proposed::NAV_MESH_CACHE_NODE_HELPER)).unwrap_or(Address::NULL)
        } else {
            Address::NULL
        };
    }
    (ok, best, helper)
}

/// The nav helper of the object with this runtime ID, as 0x75b300 finds it, under the cache's lock; null none
/// (pfagent_helper_of).
pub fn helper_of(id: u64) -> Address {
    let test = STATE.cache_test.get();
    let cache = if test.is_null() {
        match read_pointer(x4::image::address(nav_mesh_cache::global::INSTANCE.rva)) {
            Some(cache) => cache,
            None => return Address::NULL,
        }
    } else {
        test
    };
    if cache.is_null() || id == 0 {
        return Address::NULL;
    }
    let head = cache.offset(nav_mesh_cache::HELPERS);
    let (ok, best, helper) = if test.is_null() {
        X4Lock::at(cache.offset(nav_mesh_cache::HELPERS_LOCK)).with(|| walk_map(head, id))
    } else {
        walk_map(head, id)
    };
    if ok && best != head { helper } else { Address::NULL }
}

/// The agent at `index` of the helper's crowd, when it is active and the entity's (its ID as the user data)
/// (pfagent_owns).
pub fn owns(helper: Address, index: i32, id: u64) -> bool {
    if helper.is_null() || index < 0 {
        return false;
    }
    let Some(agents) = crowd_agents(helper) else {
        return false;
    };
    let (count, agents) = agents;
    if !(0..=AGENTS_LIMIT).contains(&count) || index >= count {
        return false;
    }
    let agent = agents.offset(index as usize * crowd_agent::proposed::SIZE as usize);
    agent.offset(crowd_agent::proposed::ACTIVE).read::<u8>().is_some_and(|active| active != 0)
        && agent.offset(crowd_agent::proposed::USER_DATA).read::<u64>() == Some(id)
}

/// A helper's crowd: its agent count and agent array, read guarded; None when unreadable or null (C's read_local
/// chain helper -> crowd -> count, agents).
pub fn crowd_agents(helper: Address) -> Option<(i32, Address)> {
    let crowd = read_pointer(helper.offset(nav_helper::proposed::CROWD)).filter(|c| !c.is_null())?;
    let count = crowd.offset(crowd::proposed::AGENT_COUNT).read::<i32>()?;
    let agents = read_pointer(crowd.offset(crowd::proposed::AGENTS)).filter(|a| !a.is_null())?;
    Some((count, agents))
}
