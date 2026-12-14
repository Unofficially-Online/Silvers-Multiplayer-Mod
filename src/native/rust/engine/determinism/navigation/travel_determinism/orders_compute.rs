//! A batch's order hash (C's travel_hash_batch): the members in the order UpdateBatch visits them, from the resume
//! node, skipping the sentinel, for the member count; their saved IDs make it comparable between PCs.
use x4::Address;
use x4::data::{component, navigation_agent, pathing_batch, pathing_list_node};
use x4::guard::{self, Filter};

use super::c_api::{fnv_word, saved_id};
use super::types::CAPACITY;

/// The members folded into `hash` (C's __try block): the new hash, the members, those without a saved ID.
fn compute_members(batch: Address, mut hash: u64) -> Option<(u64, u64, u64)> {
    let members = batch.offset(pathing_batch::proposed::MEMBER_COUNT).load_plain::<u64>();
    let sentinel = batch.offset(pathing_batch::proposed::SENTINEL).load_plain::<Address>();
    let mut node = batch.offset(pathing_batch::RESUME_NODE).load_plain::<Address>();
    if sentinel.is_null() || members > CAPACITY {
        return None;
    }
    let mut agents = 0u64;
    let mut unmapped = 0u64;
    for _ in 0..members {
        if node.value() == sentinel.value() {
            node = sentinel.offset(pathing_list_node::proposed::NEXT).load_plain::<Address>();
        }
        if node.is_null() || node.value() == sentinel.value() {
            return None;
        }
        let agent = node.offset(pathing_list_node::proposed::AGENT).load_plain::<Address>();
        let object = if agent.is_null() {
            Address::NULL
        } else {
            agent.offset(navigation_agent::COMPONENT).load_plain::<Address>()
        };
        let runtime = if object.is_null() {
            0
        } else {
            object.offset(component::RUNTIME_ID.offset).load_plain::<u64>()
        };
        let saved = if runtime != 0 { saved_id(runtime) } else { 0 };
        if saved == 0 {
            unmapped += 1;
        }
        hash = fnv_word(hash, saved);
        agents += 1;
        node = node.offset(pathing_list_node::proposed::NEXT).load_plain::<Address>();
    }
    Some((hash, agents, unmapped))
}

/// The batch's members folded into `hash` (FNV over each saved ID, 0 for none): the new hash, the members and those
/// without a saved ID. None for a batch without a sentinel, over CAPACITY members, a list that ends early, or a fault.
pub fn compute_batch_order(batch: Address, hash: u64) -> Option<(u64, u64, u64)> {
    guard::catch(Filter::Any, || compute_members(batch, hash)).ok().flatten()
}
