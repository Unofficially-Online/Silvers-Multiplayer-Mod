//! One run's row: opened for a fixture actor's context on the UI thread while there is room (its reads in C's
//! order, one READ fault for the first that fails), closed with the RNG word and the wake mask after the run.
use x4::c::Opaque;
use x4::data::{ai_script_context, script_event_handler};
use x4::{Address, Ordering, os};

use super::c_api;
use super::state::STATE;
use super::types::{LIMIT, Sample};

/// The thread's RNG word through `rng` (C's `rng ? *rng : 0`).
pub fn rng_value(rng: Address) -> u64 {
    if rng.is_null() { 0 } else { rng.load_plain::<u64>() }
}

/// Open a row of `kind` for `context` (C's interrupt_begin): its index in the rows, or None (no row).
pub fn sample_begin(context: Opaque, kind: u32, rng: Address) -> Option<usize> {
    if c_api::gate_play_mode() != 0 && STATE.seeded.get() == 0 {
        return None;
    }
    let actor =
        if c_api::stats_active() != 0 && c_api::boot_phase() == 3 { c_api::ai_actor(context) } else { 0 };
    if actor == 0 {
        return None;
    }
    if os::thread_id() != c_api::ui_thread() {
        c_api::fault_thread(actor);
        return None;
    }
    let index = STATE.count.get();
    if index as usize == LIMIT {
        c_api::count_dropped();
        if STATE.seeded.get() != 0 {
            STATE.failures.fetch_add(1, Ordering::SeqCst);
        }
        return None;
    }
    STATE.count.set(index + 1);
    let mut s = Sample::ZERO;
    s.tick = c_api::stats_issued();
    let ordinal = STATE.calls.get().wrapping_add(1);
    STATE.calls.set(ordinal);
    s.ordinal = ordinal;
    s.actor = actor;
    s.kind = kind;
    if !sample_read(context, rng, &mut s) {
        c_api::fault_read(actor, s.pc, &s.script);
    }
    s.rng_before = rng_value(rng);
    STATE.samples.set_at(index as usize, s);
    Some(index as usize)
}

/// The row's reads in C's order, each value stored as it succeeds; false at the first that fails (no RNG word
/// counts as a failed read).
fn sample_read(context: Opaque, rng: Address, s: &mut Sample) -> bool {
    if rng.is_null() || c_api::ai_script(context, &mut s.script) == 0 {
        return false;
    }
    let c = Address::new(context.value());
    let Some(event) = c.offset(script_event_handler::EVENT_ID).read::<u32>() else { return false };
    s.event = event;
    let Some(mask) = c.offset(ai_script_context::WAKE_MASK).read::<u32>() else { return false };
    s.flags_before = mask;
    let Some(pc) = c.offset(ai_script_context::VARIABLE_BASE).read::<u64>() else { return false };
    s.pc = pc;
    let Some(first_type) = c.offset(ai_script_context::EVENT_ARG0_TYPE).read::<u32>() else { return false };
    s.types[0] = first_type;
    let Some(second_type) = c.offset(ai_script_context::EVENT_ARG1_TYPE).read::<u32>() else { return false };
    s.types[1] = second_type;
    let Some(first_value) = c.offset(ai_script_context::EVENT_ARG0_VALUE).read::<u64>() else { return false };
    s.values[0] = first_value;
    let Some(second_value) = c.offset(ai_script_context::EVENT_ARG1_VALUE.offset).read::<u64>() else {
        return false;
    };
    s.values[1] = second_value;
    true
}

/// Close row `index` after the run of `context` (C's interrupt_end): the RNG word after it and the wake mask (an
/// END fault when unreadable).
pub fn sample_end(index: Option<usize>, context: Opaque, rng: Address) {
    let Some(i) = index else { return };
    let mut s = STATE.samples.at(i);
    s.rng_after = rng_value(rng);
    let mask = Address::new(context.value()).offset(ai_script_context::WAKE_MASK).read::<u32>();
    if let Some(mask) = mask {
        s.flags_after = mask;
    }
    STATE.samples.set_at(i, s);
    if mask.is_none() {
        c_api::fault_end(s.actor, s.pc, &s.script);
    }
}

/// An unwind through a run (`event`: an event delivery) as C's interrupt_fault(IFAULT_UNWIND or
/// IFAULT_EVENT_UNWIND, ...): the row's actor, pc and script when there is a row, else zeros and no script.
pub fn unwind_fault(index: Option<usize>, event: bool) {
    match (index, event) {
        (Some(i), false) => {
            let s = STATE.samples.at(i);
            c_api::fault_unwind(s.actor, s.pc, &s.script);
        }
        (Some(i), true) => {
            let s = STATE.samples.at(i);
            c_api::fault_event_unwind(s.actor, s.pc, &s.script);
        }
        (None, false) => c_api::fault_unwind_bare(),
        (None, true) => c_api::fault_event_unwind_bare(),
    }
}
