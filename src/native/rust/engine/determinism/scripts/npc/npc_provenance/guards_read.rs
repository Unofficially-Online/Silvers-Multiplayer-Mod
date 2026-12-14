//! The guard of an ExecState: its context value's type tag and value, the owner they name (a cue or an AI
//! script context) and the owner's ID; read again to see that nothing moved (C's npc_provenance_guard_read,
//! _guard_same). And the failure count every part raises.
use x4::Address;
use x4::data::{ai_script_context, cue, exec_state, script_event_handler};

use super::c_api;
use super::state::STATE;
use super::types::Guard;

/// The guard of the ExecState at `exec` into `g` (zeroed first, filled as far as it is read): true when its
/// owner and the owner's ID were read, or its tag names an owner type not supported (then no owner).
pub fn guard_read(exec: usize, g: &mut Guard) -> bool {
    *g = Guard::ZERO;
    g.exec = exec;
    if exec == 0 {
        return false;
    }
    let state = Address::new(exec);
    let Some(tag) = state.offset(exec_state::CONTEXT_TYPE).read::<u32>() else {
        return false;
    };
    g.tag = tag;
    let Some(value) = state.offset(exec_state::CONTEXT_DATA).read::<usize>() else {
        return false;
    };
    g.value = value;
    // The context value points at the owner's script reference inside it.
    let base = match g.tag {
        cue::CONTEXT_REF_TYPE => cue::SCRIPT_REF_BASE,
        ai_script_context::SCRIPT_REF_TYPE => ai_script_context::SCRIPT_REF_BASE,
        _ => return true,
    };
    if g.value < base {
        return false;
    }
    g.context = g.value - base;
    match Address::new(g.context).offset(script_event_handler::ID.offset).read::<u64>() {
        Some(id) => {
            g.id = id;
            id != 0
        }
        None => false,
    }
}

/// The guard `g` reads the same again.
pub fn guard_same(g: &Guard) -> bool {
    let mut now = Guard::ZERO;
    guard_read(g.exec, &mut now) && *g == now
}

/// One failure (C's npc_provenance_failure): ours and the interrupt hooks'.
pub fn failure() {
    STATE.failures.bump();
    c_api::failure_bump();
}
