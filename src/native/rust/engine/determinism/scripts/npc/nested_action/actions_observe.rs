//! The observer: X4's action exactly once; under a fixture actor's interrupt instruction, on the UI thread, the
//! action gets a row (read before, RNG word and counter after), the current row is its own while it runs and comes
//! back however the action leaves, an unwind counted as a fault (C's nested_action_observe).
use x4::c::{Opaque, Word, refer};
use x4::data::exec_state;
use x4::guard::{self, Flow};
use x4::{Address, os};

use super::actions_read::action_read;
use super::c_api::{self, ActionFn, Fault};
use super::state::STATE;
use super::types::{DEPTH_MAX, LIMIT, Sample};

/// Row `index` as C's pointer (nested_current; npc_action and the tests follow it).
fn row_pointer(index: usize) -> *mut Sample {
    STATE.actions.as_ptr().cast::<Sample>().wrapping_add(index)
}

/// X4's action `original` of `node` once; its row when a fixture interrupt instruction runs on the UI thread.
pub fn observe(original: ActionFn, node: Opaque, exec: Opaque, frame: Opaque, rng: Option<Word<u64>>) {
    if os::thread_id() != c_api::ui_thread() || !c_api::interrupt_present() || !c_api::step_present() {
        c_api::action_call(original, node, exec, frame);
        return;
    }
    if STATE.count.get() as usize == LIMIT {
        c_api::dropped_bump();
        c_api::action_call(original, node, exec, frame);
        return;
    }
    let Some(word) = rng else {
        c_api::fault(Fault::Rng, c_api::interrupt_actor(), 0, 0, c_api::interrupt_script());
        c_api::action_call(original, node, exec, frame);
        return;
    };
    let index = STATE.count.get() as usize;
    STATE.count.set(STATE.count.get() + 1);
    let mut s = Sample::ZERO;
    s.tick = c_api::stats_issued();
    STATE.calls.set(STATE.calls.get() + 1);
    s.ordinal = STATE.calls.get();
    s.interrupt = c_api::interrupt_ordinal();
    s.step = c_api::step_ordinal();
    s.actor = c_api::interrupt_actor();
    let previous = STATE.current.get();
    let enclosing = refer(previous.cast_const()).copied();
    s.parent = enclosing.map_or(0, |row| row.ordinal);
    s.depth = enclosing.map_or(1, |row| row.depth + 1);
    let script = c_api::interrupt_script();
    if s.depth > DEPTH_MAX {
        c_api::fault(Fault::Depth, s.actor, 0, s.depth, script);
    } else if frame.value() != exec.value().wrapping_add(exec_state::CONTEXT_VALUE) {
        c_api::fault(Fault::Frame, s.actor, 0, s.depth, script);
    } else if !action_read(node, exec, &mut s) {
        c_api::fault(Fault::Read, s.actor, s.pc, s.depth, script);
    }
    s.before = word.get();
    STATE.actions.set_at(index, s);
    STATE.current.set(row_pointer(index));
    guard::finally_flow(
        || {
            action_run(original, node, exec, frame, word, index, previous);
            Flow::Done(())
        },
        |abnormal| {
            STATE.current.set(previous);
            if abnormal {
                let row = STATE.actions.at(index);
                c_api::fault(Fault::Unwind, row.actor, row.pc, row.depth, c_api::current_script());
            }
        },
    );
}

/// The body of C's __try: the action, the current row back, the RNG word, counter and flags after it.
fn action_run(
    original: ActionFn,
    node: Opaque,
    exec: Opaque,
    frame: Opaque,
    word: Word<u64>,
    index: usize,
    previous: *mut Sample,
) {
    c_api::action_call(original, node, exec, frame);
    STATE.current.set(previous);
    let mut s = STATE.actions.at(index);
    s.after = word.get();
    let e = Address::new(exec.value());
    let next = e.offset(exec_state::PROGRAM_COUNTER).read::<u64>();
    if let Some(next) = next {
        s.next = next;
    }
    let flags = next.and(e.offset(exec_state::FLAGS).read::<u16>());
    if let Some(flags) = flags {
        s.flags_after = u32::from(flags);
    }
    STATE.actions.set_at(index, s);
    if flags.is_none() {
        c_api::fault(Fault::After, s.actor, s.pc, s.depth, c_api::current_script());
    }
}
