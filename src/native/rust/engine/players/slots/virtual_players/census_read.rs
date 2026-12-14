//! The InputMapping census: an in-order walk of the input object's three multimaps (action, state, range), each
//! registration counted by its handler's kind; the unknown and addon ones listed (node: +0 parent, +8 left, +0x10
//! right, +0x20 key, +0x28 handler; the map's own head node's left link is the root, as 1255cd0 walks it).
use x4::data::image::rva::END;
use x4::data::{input, input_manager, input_mapping};
use x4::{Address, image};

use super::c_api;
use super::handler_find;
use super::state::STATE;
use super::types::{CENSUS_LIST, CensusEntry, DESCENT_STEPS, MAP_KINDS, WALK_STEPS, handler};

/// A node's link at `field`, None when unreadable.
fn link(node: Address, field: usize) -> Option<Address> {
    c_api::sample_address(node.offset(field))
}

/// One registration counted, and listed when its handler is unknown or an addon's.
fn count(kind: usize, key: i32, pointer: Address, base_at: Address) {
    let cls = handler_find::kind(pointer, base_at);
    STATE.census.with_mut(|census| census[kind][cls as usize] = census[kind][cls as usize].wrapping_add(1));
    STATE.census_nodes.bump();
    if cls != handler::UNKNOWN && cls != handler::ADDON {
        return;
    }
    let listed = STATE.census_listed.get();
    if (listed as usize) < CENSUS_LIST {
        let (h, b) = (pointer.value(), base_at.value());
        let rva = if h >= b && h - b < END as usize { (h - b) as u32 } else { u32::MAX };
        let entry = CensusEntry { kind: kind as u8, cls: cls as u8, id: key as u16, rva };
        STATE.census_list.set_at(listed as usize, entry);
        STATE.census_listed.bump();
    } else {
        STATE.census_dropped.bump();
    }
}

/// The multimap at `header` walked in order (vpl_census_tree): false when a read fails or the walk runs too long.
fn tree(header: Address, kind: usize, base_at: Address) -> bool {
    let left = input_mapping::proposed::NODE_LEFT;
    let mut steps = 0u32;
    let Some(mut x) = link(header, left) else { return false };
    if x.is_null() {
        return true;
    }
    loop {
        let Some(next) = link(x, left) else { return false };
        if next.is_null() {
            break;
        }
        x = next;
        steps += 1;
        if steps > DESCENT_STEPS {
            return false;
        }
    }
    while !x.is_null() && x != header {
        steps += 1;
        if steps > WALK_STEPS {
            return false;
        }
        let Some(key) = c_api::sample_i32(x.offset(input_mapping::proposed::NODE_KEY)) else { return false };
        let Some(pointer) = link(x, input_mapping::proposed::NODE_HANDLER) else { return false };
        let Some(right) = link(x, input_mapping::proposed::NODE_RIGHT) else { return false };
        count(kind, key, pointer, base_at);
        if !right.is_null() {
            x = right;
            loop {
                let Some(next) = link(x, left) else { return false };
                if next.is_null() {
                    break;
                }
                x = next;
                steps += 1;
                if steps > WALK_STEPS {
                    return false;
                }
            }
        } else {
            let mut child = x;
            let parent = loop {
                let Some(parent) = link(child, input_mapping::proposed::NODE_PARENT) else { return false };
                if parent.is_null() {
                    return false;
                }
                let Some(parent_left) = link(parent, left) else { return false };
                if parent_left == child {
                    break parent;
                }
                child = parent;
                steps += 1;
                if steps > WALK_STEPS {
                    return false;
                }
            };
            x = parent;
        }
    }
    true
}

/// The census taken afresh (vpl_census_take): false while the input object is missing or a walk fails.
pub fn take(base_at: Address) -> bool {
    STATE.census.with_mut(|census| census.iter_mut().for_each(|row| row.fill(0)));
    STATE.census_nodes.set(0);
    STATE.census_listed.set(0);
    STATE.census_dropped.set(0);
    let Some(object) = c_api::sample_address(image::address_in(base_at, input::global::MANAGER.rva)) else {
        return false;
    };
    if object.is_null() {
        return false;
    }
    (0..MAP_KINDS).all(|k| {
        let map = input_manager::proposed::MAPPINGS + input_manager::proposed::MAPPING_SIZE as usize * k;
        tree(object.offset(map), k, base_at)
    })
}
