//! The parent owner of a run: X4's current ExecState when the run starts, its kind (cue, AI script, other),
//! whether our provenance bracket names it (then its caller), its name, its pilot's saved ID and its
//! position, all read twice (C's npc_pilot_parent).
use x4::Address;
use x4::data::{ai_script_context, component, cue, exec_state, scripts};
use x4::image;

use super::c_api;
use super::runs_observe::text_set;
use super::types::{
    ERROR_PARENT, Guard, PARENT_AI, PARENT_CUE, PARENT_NATIVE, PARENT_OTHER, PARENT_OURS, PARENT_UNREADABLE,
    Sample,
};

/// X4's current ExecState (the global), None when unreadable.
pub fn native_current() -> Option<usize> {
    image::read_global::<usize>(&scripts::global::CURRENT_EXEC_STATE)
}

/// The parent of the run of `exec` into `s`.
pub fn parent(s: &mut Sample, exec: usize) {
    text_set(&mut s.parent_name, b"none");
    let Some(current) = native_current() else {
        s.errors |= ERROR_PARENT;
        return;
    };
    if current == 0 {
        return;
    }
    s.parent_self = u32::from(current == exec);
    let mut guard = Guard::ZERO;
    if c_api::guard_read(current, &mut guard) == 0 {
        s.parent_status = PARENT_UNREADABLE;
        s.errors |= ERROR_PARENT;
        return;
    }
    s.parent_kind = match guard.tag {
        ai_script_context::SCRIPT_REF_TYPE => PARENT_AI,
        cue::CONTEXT_REF_TYPE => PARENT_CUE,
        _ => PARENT_OTHER,
    };
    s.parent_status = PARENT_NATIVE;
    let (mut caller, mut source) = (0, 0);
    if c_api::provenance_names(current, &mut caller, &mut source) != 0 {
        s.parent_status = PARENT_OURS;
        s.parent_caller = caller;
        s.parent_caller_source = source;
    }
    if guard.tag == ai_script_context::SCRIPT_REF_TYPE {
        match ai_parent_id(s, guard.context) {
            Some(id) => s.parent_saved = c_api::world_identity_lookup(id),
            None => s.errors |= ERROR_PARENT,
        }
    } else if guard.tag == cue::CONTEXT_REF_TYPE {
        if c_api::cue_name(current, &mut s.parent_name) != 1 {
            s.errors |= ERROR_PARENT;
        }
    } else {
        text_set(&mut s.parent_name, b"unsupported");
    }
    let pc_at = Address::new(current).offset(exec_state::PROGRAM_COUNTER);
    let pc = pc_at.read::<u64>();
    if let Some(pc) = pc {
        s.parent_pc = pc;
    }
    let same = pc.is_some()
        && c_api::guard_same(&mut guard) != 0
        && pc_at.read::<u64>() == pc
        && native_current() == Some(current);
    if !same {
        s.errors |= ERROR_PARENT;
    }
}

/// An AI parent's script name into the row, then its entity's runtime ID read twice with the entity; None
/// when any of it fails.
fn ai_parent_id(s: &mut Sample, context: usize) -> Option<u64> {
    if c_api::script_name(context, &mut s.parent_name) == 0 {
        return None;
    }
    let entity_at = Address::new(context).offset(ai_script_context::ENTITY);
    let entity = entity_at.read::<usize>().filter(|&entity| entity != 0)?;
    let id_at = Address::new(entity).offset(component::RUNTIME_ID.offset);
    let id = id_at.read::<u64>()?;
    (entity_at.read::<usize>() == Some(entity) && id_at.read::<u64>() == Some(id)).then_some(id)
}
