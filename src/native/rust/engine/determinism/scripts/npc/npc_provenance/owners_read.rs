//! The owner of a traced cue execution: X4's current ExecState when its frame began. Its kind (cue, AI
//! script, other), whether our bracket names it (then its caller), its name or its pilot's saved ID, and the
//! action it runs, every value read twice (C's npc_provenance_owner).
use x4::Address;
use x4::data::{ai_script_context, component, cue, exec_state};

use super::c_api;
use super::cues_read::cue_read;
use super::frames_scope::frame_at;
use super::guards_read::{guard_read, guard_same};
use super::types::{
    FLAG_MOVED, FLAG_OWNER, Frame, Guard, OWNER_AI, OWNER_CUE, OWNER_NATIVE, OWNER_OTHER, OWNER_OURS,
    PC_LIMIT, PHASE_RUNNING, Sample, text_set,
};

/// The owner of the execution `frame` brackets into `s`.
pub fn owner(s: &mut Sample, frame: &Frame) {
    text_set(&mut s.owner.name, b"none");
    let native_parent = frame.native_parent.get();
    if native_parent == 0 {
        return;
    }
    let mut owner = Guard::ZERO;
    if native_parent == frame.own.get().exec || !guard_read(native_parent, &mut owner) {
        s.flags |= FLAG_OWNER;
        return;
    }
    // X4's owner, not covered by our bracket on the interpreter entry.
    s.owner_status = OWNER_NATIVE;
    if let Some(previous) = frame_at(frame.previous.get())
        && c_api::denied_depth() == 0
        && previous.scope_phase.get() == PHASE_RUNNING
        && previous.own.get().exec == native_parent
    {
        if previous.readable.get() == 0 || previous.own.get() != owner {
            s.flags |= FLAG_MOVED;
            return;
        }
        s.owner_status = OWNER_OURS;
        s.owner_caller = previous.caller.get();
        s.owner_caller_raw = previous.caller_raw.get();
        s.owner_caller_source = previous.caller_source.get();
    }
    s.owner_kind = match owner.tag {
        cue::CONTEXT_REF_TYPE => OWNER_CUE,
        ai_script_context::SCRIPT_REF_TYPE => OWNER_AI,
        _ => OWNER_OTHER,
    };
    match owner.tag {
        cue::CONTEXT_REF_TYPE => {
            if !cue_read(owner.context, &mut s.owner) {
                s.flags |= FLAG_OWNER;
            }
        }
        ai_script_context::SCRIPT_REF_TYPE => match ai_owner_id(s, owner.context) {
            // A missing map is explicit, never a runtime-ID fallback.
            Some(id) => s.owner_saved = c_api::world_identity_lookup(id),
            None => s.flags |= FLAG_OWNER,
        },
        _ => text_set(&mut s.owner.name, b"unsupported"),
    }
    let (pc, program) = action_read(s, owner.exec);
    let state = Address::new(owner.exec);
    let same = guard_same(&owner)
        && state.offset(exec_state::PROGRAM_COUNTER).read::<u64>() == Some(pc)
        && state.offset(exec_state::PROGRAM).read::<usize>() == Some(program);
    if !same {
        s.flags |= FLAG_MOVED;
    }
}

/// An AI owner's script name into the row, then its entity's runtime ID read twice with the entity; None
/// when any of it fails.
fn ai_owner_id(s: &mut Sample, context: usize) -> Option<u64> {
    if c_api::script_name(context, &mut s.owner.name) == 0 {
        return None;
    }
    let entity_at = Address::new(context).offset(ai_script_context::ENTITY);
    let entity = entity_at.read::<usize>().filter(|&e| e != 0)?;
    let id_at = Address::new(entity).offset(component::RUNTIME_ID.offset);
    let id = id_at.read::<u64>().filter(|&id| id != 0)?;
    (entity_at.read::<usize>() == Some(entity) && id_at.read::<u64>() == Some(id)).then_some(id)
}

/// The owner's position and action into the row (X4 raises the position before it calls the owning action:
/// the node before it); the position and program as read, for the second read (0 where unread).
fn action_read(s: &mut Sample, exec: usize) -> (u64, usize) {
    let state = Address::new(exec);
    let read = state.offset(exec_state::PROGRAM_COUNTER).read::<u64>();
    let Some(pc) = read.filter(|&pc| pc <= PC_LIMIT) else {
        s.flags |= FLAG_OWNER;
        // A position past the limit is still the one compared with the second read.
        return (read.unwrap_or(0), 0);
    };
    s.owner_pc = pc;
    let mut program = 0;
    let node = if pc != 0 {
        state.offset(exec_state::PROGRAM).read::<usize>().and_then(|at| {
            program = at;
            action_node(at, pc)
        })
    } else {
        None
    };
    match node.and_then(|node| c_api::action_read(node, exec)) {
        Some([action_pc, action_type, action]) => {
            s.owner_pc = action_pc;
            s.owner_type = action_type;
            s.owner_action = action;
        }
        None => s.flags |= FLAG_OWNER,
    }
    (pc, program)
}

/// Node `pc - 1` of the program at `program` (its nodes' bounds read first): None when the bounds are
/// unreadable or not whole nodes, or `pc` is past them.
fn action_node(program: usize, pc: u64) -> Option<usize> {
    let mut bounds = [0usize; 2];
    if !Address::new(program).read_slice(&mut bounds) {
        return None;
    }
    let [first, end] = bounds;
    let span = end.checked_sub(first)?;
    if span & 7 != 0 || pc > (span / 8) as u64 {
        return None;
    }
    Address::new(first).offset((pc as usize - 1) * 8).read::<usize>()
}
