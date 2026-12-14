//! Runs: around each AI script run (interpreter, run range or event) of the watched pilot on the UI thread, a
//! row: its context token, script name, position, event, value types and wake mask before and after, the RNG
//! word before and after, its parent owner, and whether its context retired during the run. Every value is
//! read twice; a change while read is an error, never a guess (C's npc_pilot_begin, npc_pilot_end).
use core::ffi::c_char;
use core::sync::atomic::Ordering;

use x4::c::{Word, refer};
use x4::data::script_event_handler::proposed::{EVENT_FIRST_VALUE_TYPE, EVENT_SECOND_VALUE_TYPE};
use x4::data::{ai_script_context, component, exec_state, script_event_handler};
use x4::{Address, os};

use super::c_api;
use super::parents_read::parent;
use super::state::STATE;
use super::tokens_assign::token;
use super::types::{
    AFTER_ENTITY, AFTER_MOVED, AFTER_RETIRED, AFTER_SAME, AFTER_UNREADABLE, DEPTH, ENTERED, ERROR_CHANGED,
    ERROR_READ, ERROR_SCOPE, KIND_EVENT, LIMIT, NESTED_TOO_DEEP, NOT_ENTERED, OPTION_NPC_DIAG, PHASE_RUNNING,
    SAVED, Sample, Scope,
};
use super::watch_arm::failure;

/// C's strcpy of a literal into a row's char array.
pub fn text_set(to: &mut [c_char], text: &[u8]) {
    let mut places = to.iter_mut();
    for (place, &byte) in places.by_ref().zip(text) {
        *place = byte as c_char;
    }
    if let Some(end) = places.next() {
        *end = 0;
    }
}

/// The row at `sample` (a row of the table, or a test's).
fn row_word(sample: *mut Sample) -> Word<Sample> {
    Word::from_c(sample).expect("npc_pilot_sample")
}

/// Row `index` as C's pointer (the scope's sample; interrupt writes its origin through it).
fn row_pointer(index: usize) -> *mut Sample {
    STATE.samples.as_ptr().cast::<Sample>().wrapping_add(index)
}

/// The scope at `scope_at` (C's caller's record).
fn scope_of<'a>(scope_at: *mut Scope) -> &'a Scope {
    refer(scope_at.cast_const()).expect("npc_pilot_scope")
}

/// What a run's context reads as at its start: its ID, its entity and the entity's runtime ID, each stored
/// into the scope as read; None when one is missing or 0.
fn context_read(scope: &Scope) -> Option<()> {
    let context = Address::new(scope.context.get());
    if context.is_null() {
        return None;
    }
    scope.id.set(context.offset(ai_script_context::ID).read::<u64>()?);
    if scope.id.get() == 0 {
        return None;
    }
    scope.entity.set(context.offset(ai_script_context::ENTITY).read::<usize>()?);
    if scope.entity.get() == 0 {
        return None;
    }
    scope.entity_id.set(Address::new(scope.entity.get()).offset(component::RUNTIME_ID.offset).read::<u64>()?);
    (scope.entity_id.get() != 0).then_some(())
}

/// The address the run's position is read at: the ExecState's position, or for an event (no ExecState) the
/// context's +0x140 (its variable base, which C reads as the stored position).
fn pc_address(scope: &Scope) -> Address {
    match scope.exec.get() {
        0 => Address::new(scope.context.get()).offset(ai_script_context::VARIABLE_BASE),
        exec => Address::new(exec).offset(exec_state::PROGRAM_COUNTER),
    }
}

/// The ExecState still holds the run's context: its tag read and compared, then its value (C's order).
fn exec_same(exec: Address, value: usize) -> bool {
    exec.offset(exec_state::CONTEXT_TYPE).read::<u32>() == Some(ai_script_context::SCRIPT_REF_TYPE)
        && exec.offset(exec_state::CONTEXT_DATA).read::<usize>() == Some(value)
}

/// The ExecState's context tag and value, None when either is unreadable.
fn exec_context(exec: Address) -> Option<(u32, usize)> {
    let tag = exec.offset(exec_state::CONTEXT_TYPE).read::<u32>()?;
    Some((tag, exec.offset(exec_state::CONTEXT_DATA).read::<usize>()?))
}

/// The run's start values into the row: script name, position, event, value types and wake mask (None when
/// one fails; each stored as read).
fn start_read(s: &mut Sample, scope: &Scope, rng: Option<Word<u64>>) -> Option<()> {
    let context = Address::new(scope.context.get());
    if s.context == 0 || rng.is_none() || c_api::script_name(scope.context.get(), &mut s.script) == 0 {
        return None;
    }
    s.pc_before = pc_address(scope).read::<u64>()?;
    s.event = context.offset(script_event_handler::EVENT_ID).read::<u32>()?;
    s.types[0] = context.offset(EVENT_FIRST_VALUE_TYPE).read::<u32>()?;
    s.types[1] = context.offset(EVENT_SECOND_VALUE_TYPE).read::<u32>()?;
    s.flags_before = context.offset(ai_script_context::WAKE_MASK).read::<u32>()?;
    Some(())
}

/// The context, its entity and the ExecState's context value read again equal to the scope's.
fn identity_same(scope: &Scope, exec: Address) -> bool {
    let context = Address::new(scope.context.get());
    let entity_same = context.offset(ai_script_context::ID).read::<u64>() == Some(scope.id.get())
        && context.offset(ai_script_context::ENTITY).read::<usize>() == Some(scope.entity.get())
        && Address::new(scope.entity.get()).offset(component::RUNTIME_ID.offset).read::<u64>()
            == Some(scope.entity_id.get());
    let context_same = exec.is_null() || exec_same(exec, scope.value.get());
    entity_same && context_same
}

/// The start values read again equal to the row's.
fn start_same(s: &Sample, scope: &Scope) -> bool {
    let context = Address::new(scope.context.get());
    pc_address(scope).read::<u64>() == Some(s.pc_before)
        && context.offset(script_event_handler::EVENT_ID).read::<u32>() == Some(s.event)
        && context.offset(EVENT_FIRST_VALUE_TYPE).read::<u32>() == Some(s.types[0])
        && context.offset(EVENT_SECOND_VALUE_TYPE).read::<u32>() == Some(s.types[1])
        && context.offset(ai_script_context::WAKE_MASK).read::<u32>() == Some(s.flags_before)
}

/// A run of `exec` (NULL: an event of `event_context`; kind 1 interpreter, 2 run range, 3 event) starts: for
/// the watched pilot a row opens and `scope_at` becomes current. ENTERED, NESTED_TOO_DEEP or NOT_ENTERED.
#[allow(clippy::too_many_arguments)]
pub fn begin(
    scope_at: *mut Scope,
    exec: Address,
    event_context: Address,
    kind: u32,
    rng: Option<Word<u64>>,
    begin: u64,
    end: u64,
    mode: u32,
) -> i32 {
    if STATE.enabled.get() == 0
        || c_api::boot_options() & OPTION_NPC_DIAG == 0
        || c_api::stats_active() == 0
        || c_api::boot_phase() != PHASE_RUNNING
    {
        return NOT_ENTERED;
    }
    let scope = scope_of(scope_at);
    scope.clear();
    scope.exec.set(exec.value());
    if kind == KIND_EVENT {
        scope.context.set(event_context.value());
    } else {
        let tag = if exec.is_null() { None } else { exec.offset(exec_state::CONTEXT_TYPE).read::<u32>() };
        let Some(tag) = tag else {
            STATE.unreadable.fetch_add(1, Ordering::SeqCst);
            return NOT_ENTERED;
        };
        if tag != ai_script_context::SCRIPT_REF_TYPE {
            return NOT_ENTERED;
        }
        let value = exec.offset(exec_state::CONTEXT_DATA).read::<usize>();
        if let Some(value) = value {
            scope.value.set(value);
        }
        if value.is_none_or(|value| value < ai_script_context::SCRIPT_REF_BASE) {
            STATE.unreadable.fetch_add(1, Ordering::SeqCst);
            return NOT_ENTERED;
        }
        scope.context.set(scope.value.get() - ai_script_context::SCRIPT_REF_BASE);
    }
    if context_read(scope).is_none() {
        STATE.unreadable.fetch_add(1, Ordering::SeqCst);
        return NOT_ENTERED;
    }
    let saved = c_api::world_identity_lookup(scope.entity_id.get());
    if saved == 0 {
        STATE.unmapped.fetch_add(1, Ordering::SeqCst);
        return NOT_ENTERED;
    }
    if saved != SAVED {
        return NOT_ENTERED;
    }
    if os::thread_id() != c_api::ui_thread() {
        STATE.foreign.fetch_add(1, Ordering::SeqCst);
        return NOT_ENTERED;
    }
    let previous_at = c_api::pilot_current();
    let previous = refer(previous_at.cast_const()).map(|previous| row_word(previous.sample.get()).get());
    if c_api::overflow_depth() != 0 || previous.is_some_and(|previous| previous.depth >= DEPTH) {
        c_api::set_overflow_depth(c_api::overflow_depth() + 1);
        STATE.overflows.fetch_add(1, Ordering::SeqCst);
        failure();
        return NESTED_TOO_DEEP;
    }
    let index = STATE.count.get() as usize;
    if index == LIMIT {
        STATE.overflows.fetch_add(1, Ordering::SeqCst);
        failure();
        return NOT_ENTERED;
    }
    STATE.count.set(index as u32 + 1);
    let mut s = Sample::ZERO;
    scope.sample.set(row_pointer(index));
    scope.previous.set(previous_at);
    s.depth = previous.map_or(1, |previous| previous.depth + 1);
    s.nest = previous.map_or(0, |previous| previous.ordinal);
    s.tick = c_api::stats_issued();
    s.ordinal = (STATE.calls.fetch_add(1, Ordering::SeqCst) + 1) as u64;
    STATE.sequence.set(STATE.sequence.get() + 1);
    s.enter = STATE.sequence.get();
    s.kind = kind;
    s.begin = begin;
    s.end = end;
    s.mode = mode;
    s.rng_before = rng.map_or(0, Word::get);
    s.context = token(scope.context.get(), scope.id.get());
    text_set(&mut s.script, b"unreadable");
    text_set(&mut s.script_after, b"unresolved");
    if start_read(&mut s, scope, rng).is_none() {
        s.errors |= ERROR_READ;
    }
    parent(&mut s, exec.value());
    // Both checks always run (C's two separate tests).
    let identity = identity_same(scope, exec);
    let start = start_same(&s, scope);
    if !identity || !start {
        s.errors |= ERROR_CHANGED;
    }
    if s.errors != 0 {
        failure();
    }
    STATE.samples.set_at(index, s);
    c_api::set_pilot_current(scope_at);
    ENTERED
}

/// The run's end values into the row: AFTER_SAME with its position, wake mask and script name when the
/// context, its entity and the ExecState's context are still the run's (all read twice), else why not.
fn end_read(s: &mut Sample, scope: &Scope) -> u32 {
    let context = Address::new(scope.context.get());
    let exec = Address::new(scope.exec.get());
    let entity_id_at = Address::new(scope.entity.get()).offset(component::RUNTIME_ID.offset);
    let Some(id) = context.offset(ai_script_context::ID).read::<u64>() else {
        return AFTER_UNREADABLE;
    };
    if id != scope.id.get() {
        return AFTER_RETIRED;
    }
    if !exec.is_null() {
        let Some((tag, value)) = exec_context(exec) else {
            return AFTER_UNREADABLE;
        };
        if tag != ai_script_context::SCRIPT_REF_TYPE || value != scope.value.get() {
            return AFTER_MOVED;
        }
    }
    let entity = context.offset(ai_script_context::ENTITY).read::<usize>();
    let entity_id = entity.and_then(|_| entity_id_at.read::<u64>());
    let (Some(entity), Some(entity_id)) = (entity, entity_id) else {
        return AFTER_UNREADABLE;
    };
    if entity != scope.entity.get() || entity_id != scope.entity_id.get() {
        return AFTER_ENTITY;
    }
    if end_values(s, scope).is_some() { AFTER_SAME } else { AFTER_UNREADABLE }
}

/// The end's position, wake mask and script name into the row, then the context, position, entity and
/// ExecState's context read again equal (None when one fails or changed).
fn end_values(s: &mut Sample, scope: &Scope) -> Option<()> {
    let context = Address::new(scope.context.get());
    let exec = Address::new(scope.exec.get());
    let pc_at = pc_address(scope);
    s.pc_after = pc_at.read::<u64>()?;
    s.flags_after = context.offset(ai_script_context::WAKE_MASK).read::<u32>()?;
    let same = c_api::script_name(scope.context.get(), &mut s.script_after) != 0
        && context.offset(ai_script_context::ID).read::<u64>() == Some(scope.id.get())
        && pc_at.read::<u64>() == Some(s.pc_after)
        && context.offset(ai_script_context::ENTITY).read::<usize>() == Some(scope.entity.get())
        && Address::new(scope.entity.get()).offset(component::RUNTIME_ID.offset).read::<u64>()
            == Some(scope.entity_id.get())
        && (exec.is_null() || exec_same(exec, scope.value.get()));
    same.then_some(())
}

/// A run ends: its row gets the end tick, sequence, RNG word and end values, and the scope before it is the
/// thread's current one again. `entered` is begin's answer for this scope.
pub fn end(scope_at: *mut Scope, entered: i32, rng: Option<Word<u64>>) {
    if entered == NESTED_TOO_DEEP {
        if c_api::overflow_depth() != 0 {
            c_api::set_overflow_depth(c_api::overflow_depth() - 1);
        } else {
            failure();
        }
        return;
    }
    if entered == NOT_ENTERED {
        return;
    }
    let scope = scope_of(scope_at);
    let word = row_word(scope.sample.get());
    let mut s = word.get();
    s.end_tick = c_api::stats_issued();
    STATE.sequence.set(STATE.sequence.get() + 1);
    s.exit = STATE.sequence.get();
    s.returned = 1;
    s.rng_after = rng.map_or(0, Word::get);
    if c_api::pilot_current() != scope_at || rng.is_none() || s.end_tick != s.tick {
        s.errors |= ERROR_SCOPE;
        failure();
    }
    c_api::set_pilot_current(scope.previous.get());
    s.after_status = end_read(&mut s, scope);
    if s.after_status != AFTER_SAME {
        s.pc_after = 0;
        s.flags_after = 0;
        text_set(&mut s.script_after, b"unresolved");
    }
    if s.after_status == AFTER_RETIRED || s.after_status == AFTER_MOVED {
        STATE.retired.set(STATE.retired.get() + 1);
    }
    if s.after_status == AFTER_UNREADABLE || s.after_status == AFTER_ENTITY {
        STATE.after_unresolved.set(STATE.after_unresolved.get() + 1);
    }
    word.set(s);
}
