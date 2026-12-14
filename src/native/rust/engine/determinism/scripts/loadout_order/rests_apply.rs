//! X4's rest loop of an allowance division, run by the detour with the order chosen here (C's ll_rest): each node
//! gets todo / size, the first todo % size nodes one more, until todo is used up; 'canonical' takes the nodes in
//! macro ID order for the remainder, 'observe' keeps the map's order and only rows what would move.
use x4::Address;
use x4::data::{loadout_map_node, x4_map};

use super::calls_apply::fail;
use super::maps_read::{find_next, read_nodes};
use super::names_read::read_macro_name;
use super::order_compute::compute_order;
use super::rows_write::write_rest_row;
use super::state::STATE;
use super::types::{Mode, NAME, NODES};

/// One node's allowance amount, plus `units` (u32 wrapping, as C adds).
fn apply_units(node: Address, units: u32) {
    let amount = node.offset(loadout_map_node::AMOUNT);
    amount.store_plain(amount.load_plain::<u32>().wrapping_add(units));
}

/// The loop in map order over the live map, when its nodes cannot be listed (C's fallback walk).
fn apply_in_map_order(map: Address, mut todo: u32, mut left: u32, q: u32, mut rem: u32) -> u32 {
    let mut n = map.offset(x4_map::FIRST).load_plain::<Address>();
    while n != map && todo != 0 {
        if q != 0 {
            apply_units(n, q);
            todo = todo.wrapping_sub(q);
            left = left.wrapping_sub(q);
        }
        if rem != 0 && todo != 0 {
            apply_units(n, 1);
            rem -= 1;
            todo -= 1;
            left = left.wrapping_sub(1);
        }
        n = find_next(n);
    }
    left
}

/// Would the ID order give the remainder to other nodes than the map order's first `rem`?
fn compute_moved(index: &[u8; NODES], rem: usize) -> bool {
    let mut moved = false;
    let mut i = 0;
    while i < rem && !moved {
        let found = index[..rem].iter().any(|&k| k as usize == i);
        moved = !found;
        i += 1;
    }
    moved
}

/// The rest loop over `map` with `todo` units to give out; returns what is left of `left`. `detour` is the rest
/// loop's index (its row's site).
pub fn apply_rest(map: Address, mut todo: u32, mut left: u32, detour: u32) -> u32 {
    let size = map.offset(x4_map::SIZE).load_plain::<u64>();
    if size == 0 {
        return left;
    }
    // A size of 2^32 or more divides by its low half, as C does (unreachable: such a map fails read_nodes).
    let q = todo / size as u32;
    let mut rem = todo % size as u32;
    let mut nodes = [Address::NULL; NODES];
    let mut order = [Address::NULL; NODES];
    let Some(count) = read_nodes(map, &mut nodes) else {
        if STATE.mode.get() == Mode::CANONICAL {
            fail(c"nodes");
        }
        return apply_in_map_order(map, todo, left, q, rem);
    };
    order[..count].copy_from_slice(&nodes[..count]);
    if rem != 0 {
        STATE.rests.bump();
        let mut names = [[0u8; NAME]; NODES];
        let mut index = [0u8; NODES];
        for i in 0..count {
            let key = nodes[i].offset(x4::data::x4_tree_node::KEY).load_plain::<Address>();
            read_macro_name(key, &mut names[i]);
        }
        if compute_order(&names, count, &mut index) {
            let moved = compute_moved(&index, rem as usize);
            if moved {
                STATE.moved.bump();
            }
            write_rest_row(detour, &nodes, count, todo, rem, moved);
            if STATE.mode.get() == Mode::CANONICAL {
                for i in 0..count {
                    order[i] = nodes[index[i] as usize];
                }
            }
        } else {
            write_rest_row(detour, &nodes, count, todo, rem, false);
            if STATE.mode.get() == Mode::CANONICAL {
                fail(c"name");
            }
        }
    }
    for &n in &order[..count] {
        if q != 0 {
            apply_units(n, q);
            todo = todo.wrapping_sub(q);
            left = left.wrapping_sub(q);
        }
        if rem != 0 {
            if todo == 0 {
                break;
            }
            apply_units(n, 1);
            rem -= 1;
            todo -= 1;
            left = left.wrapping_sub(1);
        }
        if todo == 0 {
            break;
        }
    }
    left
}
