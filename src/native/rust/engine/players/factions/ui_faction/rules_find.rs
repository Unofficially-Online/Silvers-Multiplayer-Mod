//! X4's rule managers, read only: a kind's manager and a rule's owner as X4's own lookups find them.
use x4::Address;
use x4::data;

use super::c_api;
use super::state::STATE;
use super::types::{DEPTH_MAX, KINDS};

/// The rule manager of a kind; None when unreadable or no kind (uifac_manager).
pub fn manager(kind: u32) -> Option<Address> {
    if !(kind >= 1 && (kind as usize) < KINDS) {
        return None;
    }
    let global = x4::image::address_in(c_api::image_base(), STATE.manager_rva.at(kind as usize));
    let manager = global.read::<Address>()?;
    if manager.is_null() { None } else { Some(manager) }
}

/// A pointer at `at`; None when unreadable (uifac_ptr; C's out value is NULL then).
pub fn pointer_at(at: Address) -> Option<Address> {
    at.read::<Address>()
}

/// What X4's lookup of a rule ID finds (uifac_rule_owner's answer).
pub enum Owner {
    /// The rule exists; its owner faction.
    Found(Address),
    /// No such rule.
    None,
    /// The tree cannot be read.
    Unreadable,
}

/// The rule `id` of a kind's manager as X4's own lookups find it (uifac_rule_owner).
pub fn rule_owner(kind: u32, id: i32) -> Owner {
    let Some(m) = manager(kind) else { return Owner::Unreadable };
    let Some(mut node) = pointer_at(m.offset(data::rule_manager::proposed::TREE_ROOT.offset)) else {
        return Owner::Unreadable;
    };
    let header = m.offset(data::rule_manager::proposed::TREE_HEADER);
    let mut candidate = header;
    let mut depth = 0u32;
    while !node.is_null() {
        if depth > DEPTH_MAX {
            return Owner::Unreadable;
        }
        let Some(key) = node.offset(data::x4_tree_node::KEY).read::<i32>() else { return Owner::Unreadable };
        if key < id {
            let Some(right) = pointer_at(node.offset(data::x4_tree_node::RIGHT)) else {
                return Owner::Unreadable;
            };
            node = right;
        } else {
            candidate = node;
            let Some(left) = pointer_at(node.offset(data::x4_tree_node::LEFT)) else {
                return Owner::Unreadable;
            };
            node = left;
        }
        depth += 1;
    }
    if candidate == header {
        return Owner::None;
    }
    let Some(key) = candidate.offset(data::x4_tree_node::KEY).read::<i32>() else { return Owner::Unreadable };
    if id < key {
        return Owner::None;
    }
    let Some(value) = pointer_at(candidate.offset(data::x4_tree_node::VALUE)) else {
        return Owner::Unreadable;
    };
    if value.is_null() {
        return Owner::None;
    }
    match pointer_at(value.offset(data::rule::proposed::OWNER.offset)) {
        Some(owner) => Owner::Found(owner),
        None => Owner::Unreadable,
    }
}
