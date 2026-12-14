//! Executions: around each interpreter run of a running session on the UI thread, a named MD execution gets a row:
//! its cause from the fixture interrupt instruction running now, its parent execution and parent action, and a
//! path key from those, the cue, the program shape, the position and X4's return address. Executions of another
//! use case run as foreign (their children are never keyed); repeated causes and ambient cues stay unresolved. The
//! run happens exactly once (C's npc_trigger_observe).
use core::ffi::c_char;
use core::sync::atomic::Ordering;

use x4::c::{Opaque, Word, refer};
use x4::data::{cue, exec_state, image};
use x4::{Address, os};

use super::c_api::{self, StepView};
use super::keys_compute::{chars_copy, chars_hash, fixture_actor, fold_all};
use super::state::STATE;
use super::types::{
    AMBIENT, CANDIDATE, CUE_TEXT, DEPTH_MAX, FOREIGN, NAMED_FOREIGN, OPTION_LEGACY, PATH_SEED, PC_MAX,
    PHASE_RUNNING, TRIGGER_LIMIT, Trigger, TriggerFn, UNREADABLE, UNREADABLE_CUE,
};

/// X4's run once (C's `original(exec)`; NULL faults as C's call through it).
fn run(original: TriggerFn, exec: Opaque) {
    original.expect("npc_trigger_fn")(exec);
}

/// X4's run once as a foreign execution: executions inside it get no key.
fn foreign_run(original: TriggerFn, exec: Opaque) {
    c_api::set_foreign_depth(c_api::foreign_depth() + 1);
    run(original, exec);
    c_api::set_foreign_depth(c_api::foreign_depth() - 1);
}

/// Row `index` as C's pointer (npc_trigger_current; the tests follow it).
fn row_pointer(index: usize) -> *mut Trigger {
    STATE.triggers.as_ptr().cast::<Trigger>().wrapping_add(index)
}

/// X4's interpreter run `original` of `exec` once, observed (RNG word `rng`, X4's return address `caller`).
pub fn observe(original: TriggerFn, exec: Opaque, rng: Option<Word<u64>>, caller: u64) {
    if c_api::stats_active() == 0 || c_api::boot_phase() != PHASE_RUNNING {
        run(original, exec);
        return;
    }
    if os::thread_id() != c_api::ui_thread() {
        // The cue name cache is the UI thread's: an MD or unreadable run here counts as missing coverage.
        let tag = Address::new(exec.value()).offset(exec_state::CONTEXT_TYPE).read::<u32>();
        if tag.is_none_or(|tag| tag == cue::CONTEXT_REF_TYPE) {
            STATE.foreign_thread.fetch_add(1, Ordering::SeqCst);
        }
        run(original, exec);
        return;
    }
    let mut cue = [0 as c_char; CUE_TEXT];
    for (place, &byte) in cue.iter_mut().zip(UNREADABLE_CUE) {
        *place = byte as c_char;
    }
    let named = c_api::cue_name(exec, &mut cue);
    if named == NAMED_FOREIGN {
        foreign_run(original, exec);
        return;
    }
    STATE.seen.fetch_add(1, Ordering::SeqCst);
    let index = STATE.trigger_count.get() as usize;
    if index == TRIGGER_LIMIT {
        c_api::failure_bump();
        foreign_run(original, exec);
        return;
    }
    STATE.trigger_count.set(STATE.trigger_count.get() + 1);
    let parent_at = c_api::trigger_current();
    let s = row_begin(exec, &cue, named, rng, caller, parent_at);
    STATE.triggers.set_at(index, s);
    c_api::provenance_capture(exec, s.tick, s.ordinal);
    let mut row = STATE.triggers.at(index);
    row.before = rng.map_or(0, Word::get);
    STATE.triggers.set_at(index, row);
    c_api::set_trigger_current(row_pointer(index));
    run(original, exec);
    let mut row = STATE.triggers.at(index);
    row.after = rng.map_or(0, Word::get);
    STATE.triggers.set_at(index, row);
    if c_api::trigger_current() != row_pointer(index) {
        c_api::failure_bump();
    }
    c_api::set_trigger_current(parent_at);
}

/// The new row: its place under the parent, its cause, what could be read, and its path key when it is a
/// candidate (C's fields in C's order).
fn row_begin(
    exec: Opaque,
    cue: &[c_char; CUE_TEXT],
    named: i32,
    rng: Option<Word<u64>>,
    caller: u64,
    parent_at: *mut Trigger,
) -> Trigger {
    let mut s = Trigger::ZERO;
    s.tick = c_api::stats_issued();
    STATE.trigger_calls.set(STATE.trigger_calls.get() + 1);
    s.ordinal = STATE.trigger_calls.get();
    s.caller = caller;
    s.native_exec = exec;
    let irq_at = c_api::interrupt_now();
    s.native_irq = irq_at;
    s.legacy = u32::from(c_api::boot_options() & OPTION_LEGACY != 0);
    chars_copy(&mut s.cue, cue);
    let parent = refer(parent_at.cast_const()).copied();
    s.parent = parent.map_or(0, |p| p.ordinal);
    s.depth = parent.map_or(1, |p| p.depth + 1);
    s.status = AMBIENT;
    let step = c_api::step_read();
    if !irq_at.is_null() {
        let irq = c_api::irq_read(irq_at);
        if let Some(step) = step.filter(|t| t.parent == irq.ordinal && irq.tick == s.tick && t.tick == s.tick)
        {
            s.irq = irq.ordinal;
            s.step = step.ordinal;
            s.actor = fixture_actor(irq.actor);
            s.cause = irq.trigger_cause;
            s.status = irq.trigger_status;
        }
    }
    if c_api::foreign_depth() != 0 {
        s.status = FOREIGN;
    }
    if !readable(&mut s, exec, named, rng.is_some(), caller) {
        s.status = UNREADABLE;
    }
    if s.status == CANDIDATE {
        path_key(&mut s, cue, parent, parent_at, step);
    }
    if s.status != CANDIDATE {
        STATE.unsupported.fetch_add(1, Ordering::SeqCst);
    }
    s
}

/// Everything the path key reads, in C's order (the program shape and position are kept as far as they read).
fn readable(s: &mut Trigger, exec: Opaque, named: i32, rng: bool, caller: u64) -> bool {
    if named == 0 || !rng || s.depth > DEPTH_MAX || caller == 0 || caller >= u64::from(image::rva::END) {
        return false;
    }
    let Some(program) = c_api::program_hash(exec) else { return false };
    s.program = program;
    let Some(pc) = Address::new(exec.value()).offset(exec_state::PROGRAM_COUNTER).read::<u64>() else {
        return false;
    };
    s.pc = pc;
    pc < PC_MAX
}

/// The candidate's parent action (its parent execution's traced action, or the interrupt instruction at the top)
/// and its path key; an execution under an action it cannot claim is foreign.
fn path_key(
    s: &mut Trigger,
    cue: &[c_char; CUE_TEXT],
    parent: Option<Trigger>,
    parent_at: *mut Trigger,
    step: Option<StepView>,
) {
    let action_at = c_api::action_current();
    let action = refer(action_at.cast_const());
    let mut parent_key = 0;
    if let Some(p) = parent.filter(|p| p.native_irq == s.native_irq) {
        match action {
            Some(a) if p.status == CANDIDATE && a.valid.get() != 0 && a.owner.get() == parent_at => {
                parent_key = p.key;
                s.visit = a.visit.get();
                a.children.set(a.children.get() + 1);
                s.child = a.children.get();
                s.action_program = a.program.get();
                s.action_pc = a.pc.get();
                s.action_type = a.type_.get();
                s.action = a.action.get();
            }
            _ => s.status = FOREIGN,
        }
    } else if action.is_some() {
        s.status = FOREIGN;
    } else {
        // A candidate's status came from the interrupt instruction running now.
        let step = step.expect("interrupt_step_active");
        s.visit = step.trigger_visit;
        s.child = c_api::step_children_bump();
        s.action_pc = step.pc;
        s.action_type = step.type_;
        s.action = step.action;
    }
    if s.status == CANDIDATE {
        s.parent_key = parent_key;
        s.key = fold_all(
            PATH_SEED,
            &[
                s.cause,
                parent_key,
                s.visit,
                s.child,
                s.action_program,
                s.action_pc,
                s.action_type,
                s.action,
                chars_hash(cue),
                s.program,
                s.pc,
                s.caller,
            ],
        );
    }
}
