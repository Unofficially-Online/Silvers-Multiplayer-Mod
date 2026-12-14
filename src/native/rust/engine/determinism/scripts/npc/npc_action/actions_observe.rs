//! The lifecycle rows: every script action at the end of the nested action chain; when rows are wanted, on the UI
//! thread in a running session, an action of the NPC use cases gets a row (its cue, position, RNG words, flags),
//! the speech action's row owns its speech request, and the current row and speech owner come back on every
//! path, an unwind included (C's npc_action_wanted, npc_action_observe).
use core::ffi::c_char;

use x4::c::{Opaque, Word, refer};
use x4::data::{exec_state, speak_action};
use x4::guard::{self, Flow};
use x4::{Address, os};

use super::c_api::{self, Fault, NestedFn};
use super::names_read;
use super::state::STATE;
use super::types::{Action, CUE_TEXT, DEPTH_MAX, LIMIT, NAMED_FOREIGN, OPTION_NPC_DIAG, UNREADABLE};

/// The session phase in which the rows run.
const PHASE_RUNNING: i32 = 3;

/// Something drains the rows, outside play mode (C's npc_action_wanted).
fn wanted() -> bool {
    c_api::gate_play_mode() == 0 && (STATE.rows.get() != 0 || c_api::boot_options() & OPTION_NPC_DIAG != 0)
}

/// The row at `index` as C's pointer (npc_current, npc_speech_owner and nested_action_read write through it).
fn row_pointer(index: usize) -> *mut Action {
    STATE.actions.as_ptr().cast::<Action>().wrapping_add(index)
}

/// C's strcpy of a cue: its bytes up to and with the first 0; the row's bytes after it stay.
fn cue_copy(to: &mut [c_char; CUE_TEXT], from: &[c_char; CUE_TEXT]) {
    for (place, &byte) in to.iter_mut().zip(from.iter()) {
        *place = byte;
        if byte == 0 {
            break;
        }
    }
}

/// Every script action from the nested action hook: a row when wanted, then the nested action observer (which
/// calls X4's action once); the current row and speech owner restored on every path (C's npc_action_observe).
pub fn observe(original: NestedFn, node: Opaque, exec: Opaque, frame: Opaque, rng: *mut u64) {
    if !wanted()
        || c_api::stats_active() == 0
        || c_api::boot_phase() != PHASE_RUNNING
        || os::thread_id() != c_api::ui_thread()
    {
        c_api::nested_observe(original, node, exec, frame, rng);
        return;
    }
    let previous_speech_owner = STATE.speech_owner.get();
    let previous = STATE.current.get();
    // A nested foreign action cannot inherit an ancestor's speech ownership.
    STATE.speech_owner.set(core::ptr::null_mut());
    guard::finally_flow(
        || {
            row_observe(original, node, exec, frame, rng, previous, previous_speech_owner);
            Flow::Done(())
        },
        |abnormal| {
            STATE.current.set(previous);
            STATE.speech_owner.set(previous_speech_owner);
            if abnormal {
                c_api::fault(Fault::Unwind, 0, 0, 0, core::ptr::null());
            }
        },
    );
}

/// The body of the __try: the cue named, the row written around the nested observer's call.
fn row_observe(
    original: NestedFn,
    node: Opaque,
    exec: Opaque,
    frame: Opaque,
    rng: *mut u64,
    previous: *mut Action,
    previous_speech_owner: *mut Action,
) {
    let mut cue = [0 as c_char; CUE_TEXT];
    for (place, &byte) in cue.iter_mut().zip(UNREADABLE) {
        *place = byte as c_char;
    }
    let named = names_read::cue_name(exec, cue.as_mut_ptr());
    if named == NAMED_FOREIGN {
        c_api::nested_observe(original, node, exec, frame, rng);
        return;
    }
    if STATE.count.get() as usize == LIMIT {
        c_api::dropped_bump();
        c_api::nested_observe(original, node, exec, frame, rng);
        return;
    }
    let Some(word) = Word::from_c(rng) else {
        c_api::fault(Fault::Rng, 0, 0, 0, cue.as_ptr());
        c_api::nested_observe(original, node, exec, frame, rng);
        return;
    };
    let index = STATE.count.get() as usize;
    STATE.count.set(STATE.count.get() + 1);
    let pointer = row_pointer(index);
    let mut record = Action::ZERO;
    record.named = named as u32;
    cue_copy(&mut record.cue, &cue);
    record.state.tick = c_api::stats_issued();
    STATE.calls.set(STATE.calls.get() + 1);
    record.state.ordinal = STATE.calls.get();
    let enclosing = refer(previous.cast_const()).map(|row| row.state);
    record.state.parent = enclosing.map_or(0, |state| state.ordinal);
    record.state.depth = enclosing.map_or(1, |state| state.depth + 1);
    if c_api::step_active() != 0 {
        record.state.interrupt = c_api::step_parent();
        record.state.step = c_api::step_ordinal();
        record.state.actor = c_api::step_actor();
    }
    STATE.actions.set_at(index, record);
    let actor = record.state.actor;
    let depth = record.state.depth;
    if named == 0 {
        c_api::fault(Fault::Name, actor, 0, depth, cue.as_ptr());
    } else if depth > DEPTH_MAX {
        c_api::fault(Fault::Depth, actor, 0, depth, cue.as_ptr());
    } else if frame.value() != exec.value().wrapping_add(exec_state::CONTEXT_VALUE) {
        c_api::fault(Fault::Frame, actor, 0, depth, cue.as_ptr());
    } else if !c_api::nested_read(node, exec, Address::new(pointer as usize)) {
        // nested_action_read wrote what it could into the row before it refused.
        let pc = STATE.actions.at(index).state.pc;
        c_api::fault(Fault::Read, actor, pc, depth, cue.as_ptr());
    }
    let mut record = STATE.actions.at(index);
    record.state.before = word.get();
    STATE.actions.set_at(index, record);
    STATE.current.set(pointer);
    if named != 0 && record.state.action == u64::from(speak_action::function::EXECUTE.rva) {
        STATE.speech_owner.set(pointer);
    }
    c_api::nested_observe(original, node, exec, frame, rng);
    STATE.current.set(previous);
    STATE.speech_owner.set(previous_speech_owner);
    let mut record = STATE.actions.at(index);
    record.state.after = word.get();
    let at = Address::new(exec.value());
    let next = at.offset(exec_state::PROGRAM_COUNTER).read::<u64>();
    if let Some(next) = next {
        record.state.next = next;
    }
    let flags = next.and(at.offset(exec_state::FLAGS).read::<u16>());
    if let Some(flags) = flags {
        record.state.flags_after = u32::from(flags);
    }
    STATE.actions.set_at(index, record);
    if flags.is_none() {
        let state = record.state;
        c_api::fault(Fault::After, state.actor, state.pc, state.depth, record.cue.as_ptr());
    }
}
