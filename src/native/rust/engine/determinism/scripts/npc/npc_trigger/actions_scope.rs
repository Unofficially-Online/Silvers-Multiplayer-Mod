//! The action context: nested_action opens one around each action an execution runs, on its own stack; while the
//! action belongs to the traced execution of this thread, the context holds its read (program, position, type,
//! Execute) and the execution's action count, so an execution the action starts knows its parent action (C's
//! npc_trigger_action_begin, npc_trigger_action_end).
use core::mem::offset_of;

use x4::c::{Opaque, Word, refer};

use super::c_api;
use super::types::{ActionContext, Trigger};

/// The context at `context` opens around the action `node` of `exec`: linked as the thread's current one, and
/// read for the thread's traced execution when `exec` is its ExecState and no foreign execution runs.
pub fn begin(context: *mut ActionContext, node: Opaque, exec: Opaque) {
    let scope = refer(context.cast_const()).expect("npc_trigger_action_context");
    scope.clear();
    scope.previous.set(c_api::action_current());
    c_api::set_action_current(context);
    let current = c_api::trigger_current();
    let Some(owner) = refer(current.cast_const()).copied() else { return };
    if c_api::foreign_depth() != 0 || owner.native_exec.value() != exec.value() {
        return;
    }
    let Some(action) = c_api::action_read(node, exec) else {
        c_api::failure_bump();
        return;
    };
    scope.owner.set(current);
    scope.visit.set(visits_bump(current));
    scope.program.set(action.program);
    scope.pc.set(action.pc);
    scope.type_.set(action.type_);
    scope.action.set(action.action);
    scope.valid.set(1);
}

/// The context at `context` closes: the one before it is current again (a context closed out of order counts as
/// a failure).
pub fn end(context: *mut ActionContext) {
    if c_api::action_current() != context {
        c_api::failure_bump();
    }
    let scope = refer(context.cast_const()).expect("npc_trigger_action_context");
    c_api::set_action_current(scope.previous.get());
}

/// `++row->action_visits` on the execution row at `row` (a row of the table, or a test's): the new count.
fn visits_bump(row: *mut Trigger) -> u64 {
    let word = Word::from_c(row.wrapping_byte_add(offset_of!(Trigger, action_visits)).cast::<u64>())
        .expect("npc_trigger_sample");
    word.set(word.get() + 1);
    word.get()
}
