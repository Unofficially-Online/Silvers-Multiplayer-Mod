//! An action's reads in C's order: its node type and Execute inside X4's image, its chance, the ExecState's
//! program counter, flags and context type, the program's node list (the node at pc - 1 must be this node) and the
//! program's shape hash. Each value the row keeps is stored as it is read; the first failed read or check ends the
//! reading (C's nested_program_hash, nested_action_read).
use x4::c::Opaque;
use x4::data::image as x4_image;
use x4::data::{exec_state, script_action, script_node};
use x4::{Address, image};

use super::types::{FNV_OFFSET, FNV_PRIME, NODES_MAX, Sample, TYPE_ROOM};

/// The program's node list `[first, last)` when sane: non-NULL, ordered, a whole number of nodes, at most
/// NODES_MAX of them.
fn nodes_of(program: usize) -> Option<(u64, u64)> {
    let [first, last] = Address::new(program).read::<[u64; 2]>()?;
    if first == 0 || last < first || (last - first) & 7 != 0 || (last - first) / 8 > NODES_MAX {
        return None;
    }
    Some((first, last))
}

/// The program's shape: an FNV-1a hash of its node types' image offsets, never an address; None when any read
/// or bound fails (C's nested_program_hash).
pub fn program_hash(exec: Opaque) -> Option<u64> {
    let program = Address::new(exec.value()).offset(exec_state::PROGRAM).read::<usize>()?;
    let (first, last) = nodes_of(program)?;
    let base = image::base() as usize;
    let end = image::address(x4_image::rva::END).value();
    let mut hash = FNV_OFFSET;
    let mut at = first;
    while at < last {
        let node = Address::new(at as usize).read::<usize>()?;
        let node_type = Address::new(node).read::<usize>()?;
        if node_type < base || node_type >= end {
            return None;
        }
        hash = (hash ^ image::rva900_of(Address::new(node_type)) as u64).wrapping_mul(FNV_PRIME);
        at += 8;
    }
    Some(hash)
}

/// The action `node` that `exec` runs now, into `s` (C's nested_action_read): false at the first failure, the
/// fields read before it kept; pc is the action's own position (the counter already points past it).
pub fn action_read(node: Opaque, exec: Opaque, s: &mut Sample) -> bool {
    let base = image::base() as usize;
    let end = image::address(x4_image::rva::END).value();
    let n = Address::new(node.value());
    let e = Address::new(exec.value());
    let Some(node_type) = n.read::<usize>() else { return false };
    if node_type < base || node_type > end - TYPE_ROOM {
        return false;
    }
    let execute = Address::new(node_type).offset(script_action::slot::EXECUTE.offset()).read::<usize>();
    let Some(action) = execute else { return false };
    if action < base || action >= end {
        return false;
    }
    let Some(chance) = n.offset(script_node::CHANCE).read::<u32>() else { return false };
    s.chance = chance;
    let Some(pc) = e.offset(exec_state::PROGRAM_COUNTER).read::<u64>() else { return false };
    s.pc = pc;
    if pc == 0 {
        return false;
    }
    let Some(flags) = e.offset(exec_state::FLAGS).read::<u16>() else { return false };
    let Some(owner) = e.offset(exec_state::CONTEXT_TYPE).read::<u32>() else { return false };
    s.owner = owner;
    let Some(program) = e.offset(exec_state::PROGRAM).read::<usize>() else { return false };
    let Some((first, last)) = nodes_of(program) else { return false };
    if pc > (last - first) / 8 {
        return false;
    }
    let current = Address::new((first + (pc - 1) * 8) as usize).read::<usize>();
    if current != Some(node.value()) {
        return false;
    }
    s.pc = pc - 1;
    s.flags_before = u32::from(flags);
    s.type_ = image::rva900_of(Address::new(node_type)) as u64;
    s.action = image::rva900_of(Address::new(action)) as u64;
    // X4 does not change a program while it runs it.
    match program_hash(exec) {
        Some(hash) => {
            s.program = hash;
            true
        }
        None => false,
    }
}
