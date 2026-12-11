//! An instruction's reads in C's order: the program and its node list bounds, the node at the program counter,
//! its type and Execute inside X4's image, its chance, the ExecState's flags. Each value the row keeps is stored
//! as it is read; the first failed read or check ends the reading.
use x4::c::Opaque;
use x4::data::image as x4_image;
use x4::data::{exec_state, script_action, script_node};
use x4::{Address, image};

use super::types::{NODES_MAX, StepSample, TYPE_ROOM};

/// The instruction `exec` is about to run, into `s` (C's interrupt_step_read): false at the first failure.
pub fn step_read(exec: Opaque, s: &mut StepSample) -> bool {
    let e = Address::new(exec.value());
    let Some(program) = e.offset(exec_state::PROGRAM).read::<usize>() else { return false };
    let Some(pc) = e.offset(exec_state::PROGRAM_COUNTER).read::<u64>() else { return false };
    s.pc = pc;
    let Some(node) = node_at(program, pc) else { return false };
    let base = image::base() as usize;
    let end = image::address(x4_image::rva::END).value();
    let Some(node_type) = Address::new(node).read::<usize>() else { return false };
    if node_type < base || node_type > end - TYPE_ROOM {
        return false;
    }
    let execute = Address::new(node_type).offset(script_action::slot::EXECUTE.offset()).read::<usize>();
    let Some(action) = execute else { return false };
    if action < base || action >= end {
        return false;
    }
    let Some(chance) = Address::new(node).offset(script_node::CHANCE).read::<u32>() else { return false };
    s.chance = chance;
    let Some(flags) = e.offset(exec_state::FLAGS).read::<u16>() else { return false };
    s.type_rva = image::rva900_of(Address::new(node_type)) as u64;
    s.action = image::rva900_of(Address::new(action)) as u64;
    s.flags_before = u32::from(flags);
    true
}

/// The node at program counter `pc` of `program` when its node list is sane (non-NULL, ordered, 8-aligned, at most
/// NODES_MAX nodes, `pc` inside it) and the node's pointer reads.
fn node_at(program: usize, pc: u64) -> Option<usize> {
    let [first, last] = Address::new(program).read::<[u64; 2]>()?;
    if first == 0 || last < first || first & 7 != 0 || (last - first) & 7 != 0 {
        return None;
    }
    let count = (last - first) / 8;
    if count > NODES_MAX as u64 || pc >= count {
        return None;
    }
    Address::new((first + pc * 8) as usize).read::<usize>()
}
