//! Reading a saved Wait as X4 restores it, every read guarded: the owner (the ExecState's script value, the AI
//! script context, its entity and saved ID) and the full guard (the Wait's own fields, the script and its name,
//! the program and the blocking slot that must hold this Wait) (C's world_wait_owner, world_wait_guard_read).
use x4::Address;
use x4::c::Opaque;
use x4::data::{ai_script, ai_script_context, component, exec_state, value, wait_action};
use x4::image;
use x4::mem::Plain;

use super::c_api;
use super::types::{ACTION_BYTES, ACTIONS_MAX, EXEC_ROOM, Guard};

/// The value at `at + offset` into `place`; false when unreadable (C's read_local of sizeof the place).
fn read_to<T: Plain>(at: usize, offset: usize, place: &mut T) -> bool {
    match Address::new(at).offset(offset).read::<T>() {
        Some(found) => {
            *place = found;
            true
        }
        None => false,
    }
}

/// The bytes at `at + offset` into `place`; false when unreadable (C's read_local of the array).
fn read_bytes(at: usize, offset: usize, place: &mut [u8]) -> bool {
    Address::new(at).offset(offset).read_into(place)
}

/// The owner, the full read's first part: the record cleared, the script value, the context (X4's vtable), its
/// lifetime ID, entity and runtime ID non-zero, the saved ID (C's world_wait_owner; no script getters).
pub fn owner_read(wait: Opaque, exec: Opaque, value: Opaque, guard: &mut Guard) -> bool {
    *guard = Guard::new();
    guard.self_ = wait.value();
    guard.exec = exec.value();
    guard.value = value.value();
    let mut payload: usize = 0;
    if wait.is_null()
        || exec.is_null()
        || guard.exec > usize::MAX - EXEC_ROOM
        || guard.value != guard.exec + exec_state::CONTEXT_VALUE
        || !read_to(guard.value, 0, &mut guard.tag)
        || guard.tag != ai_script_context::REF_TYPE_AI_SCRIPT_CONTEXT
        || !read_to(guard.value, value::SCRIPT_VALUE_PAYLOAD, &mut payload)
        || payload < ai_script_context::SCRIPT_REF_BASE
    {
        return false;
    }
    guard.context = payload - ai_script_context::SCRIPT_REF_BASE;
    if !read_to(guard.context, 0, &mut guard.context_vtable)
        || guard.context_vtable != image::address(ai_script_context::global::VTABLE.rva).value()
        || !read_to(guard.context, ai_script_context::ID, &mut guard.lifetime)
        || guard.lifetime == 0
        || !read_to(guard.context, ai_script_context::ENTITY, &mut guard.entity)
        || guard.entity == 0
        || !read_to(guard.entity, component::RUNTIME_ID.offset, &mut guard.runtime)
        || guard.runtime == 0
    {
        return false;
    }
    guard.saved = c_api::world_identity_lookup(guard.runtime);
    true
}

/// The full read: the owner, the Wait's own fields, the script and its name, the program, its counter, slot,
/// start time and blocking byte; at most ACTIONS_MAX actions, the slot holding this Wait (C's world_wait_guard_read).
pub fn guard_read(wait: Opaque, exec: Opaque, value: Opaque, guard: &mut Guard) -> bool {
    if !owner_read(wait, exec, value, guard) {
        return false;
    }
    let at = guard.self_;
    let exec = guard.exec;
    if !read_to(at, 0, &mut guard.vtable)
        || !read_to(at, wait_action::SINCE_VERSION, &mut guard.since)
        || !read_to(at, wait_action::LISTENERS, &mut guard.listeners)
        || !read_bytes(at, wait_action::TIMEOUT, &mut guard.timeout)
        || !read_bytes(at, wait_action::DURATION_EXPRESSION, &mut guard.expression)
        || !read_to(guard.context, ai_script_context::SCRIPT, &mut guard.script)
        || guard.script == 0
        || !read_to(guard.script, ai_script::SAVED_VERSION, &mut guard.version)
        || c_api::ai_script(guard.context, &mut guard.name) == 0
        || !read_to(exec, exec_state::PROGRAM, &mut guard.program)
        || guard.program == 0
        || !read_to(guard.program, 0, &mut guard.begin)
        || !read_to(guard.program, ACTION_BYTES, &mut guard.end)
        || !read_to(exec, exec_state::PROGRAM_COUNTER, &mut guard.pc)
        || !read_to(exec, exec_state::BLOCKING_ACTION_INDEX, &mut guard.slot)
        || !read_to(exec, exec_state::AI_EXEC_STATE_ACTION_START_TIME, &mut guard.time)
        // C's raw 0x30: the ExecState's flags byte, its blocking flag.
        || !read_to(exec, exec_state::FLAGS, &mut guard.blocking)
    {
        return false;
    }
    let span = guard.end.wrapping_sub(guard.begin);
    if guard.begin == 0
        || guard.end < guard.begin
        || !span.is_multiple_of(ACTION_BYTES)
        || span > ACTIONS_MAX * ACTION_BYTES
        || guard.slot >= (span / ACTION_BYTES) as u64
    {
        return false;
    }
    let mut node: usize = 0;
    read_to(guard.begin + guard.slot as usize * ACTION_BYTES, 0, &mut node) && node == guard.self_
}
