//! Provenance is scoped twice. A frame identifies the director's call, and each actual call into
//! the interpreter gives its observer one chance to consume that identity.
use x4::c::Opaque;
use x4::data::{ai_director, ai_script_context, exec_state};
use x4::{Address, gate};

use super::c_api;
use super::types::{Dispatch, Frame, Run};
use super::x4_needs::{call_word, run_return};

/// The NPC diagnostic boot option enables caller provenance.
const NPC_DIAGNOSTICS: u64 = 1 << 48;

/// Only admitted frames on the UI thread participate in the provenance stack.
fn enabled() -> bool {
    c_api::boot_options() & NPC_DIAGNOSTICS != 0
        && gate::active()
        && gate::boot_phase() == 3
        && gate::on_frame_thread()
}

/// The context tag must be read successfully before the reference data is inspected.
pub fn is_script(exec: Address) -> bool {
    exec.offset(exec_state::CONTEXT_TYPE).read::<u32>() == Some(ai_script_context::REF_TYPE_AI_SCRIPT_CONTEXT)
}

/// Fill the identity in place, preserving even an incomplete pair in an invalid frame.
fn identify(exec: Opaque, frame: &Frame) -> bool {
    let state = Address::new(exec.value());
    if exec.is_null()
        || !is_script(state)
        || !c_api::read_value(state.offset(exec_state::CONTEXT_DATA), frame)
    {
        return false;
    }
    let Some(base) = frame.value.get().checked_sub(ai_script_context::SCRIPT_REF_BASE) else {
        return false;
    };
    c_api::read_id(Address::new(base).offset(ai_script_context::ID), frame) && frame.id.get() != 0
}

/// Recheck both identity words. A reused interpreter address alone cannot identify the caller.
fn same(at: Address, exec: Opaque) -> bool {
    if at.is_null() {
        return false;
    }
    let frame = c_api::frame(at);
    if frame.valid.get() == 0 || frame.exec.get() != exec {
        return false;
    }
    let current = Frame::empty();
    identify(exec, &current) && current.value.get() == frame.value.get() && current.id.get() == frame.id.get()
}

/// Push even an invalid frame so a nested call cannot inherit the outer caller.
pub fn begin(at: Address, exec: Opaque, caller: Address) -> bool {
    if !enabled() {
        return false;
    }
    at.store_plain([0u8; size_of::<Frame>()]);
    let frame = c_api::frame(at);
    frame.previous.set(c_api::current_frame());
    frame.exec.set(exec);
    let valid = c_api::installed() != 0
        && caller == run_return()
        && call_word()
            .read::<[u8; 16]>()
            .is_some_and(|word| word == c_api::patched_word().load_plain::<[u8; 16]>())
        && identify(exec, frame);
    frame.valid.set(u32::from(valid));
    c_api::set_frame(at);
    true
}

/// Restore the enclosing frame even if the observed stack is inconsistent.
pub fn end(at: Address, entered: bool) {
    if entered {
        if c_api::current_frame() != at {
            c_api::failure();
        }
        c_api::set_frame(c_api::frame(at).previous.get());
    }
}

/// Give the NPC observer the director's canonical return site exactly once for the right execution.
pub fn consume(exec: Opaque) -> u64 {
    let at = c_api::current_dispatch();
    if !enabled() || at.is_null() {
        return 0;
    }
    let dispatch = c_api::dispatch(at);
    if dispatch.consumed.get() != 0 || dispatch.owner != c_api::current_frame() || !same(dispatch.owner, exec)
    {
        return 0;
    }
    dispatch.consumed.set(1);
    u64::from(ai_director::MOVE_EXEC_STATE_RUN_RETURN)
}

/// Expose a dispatch only around X4's own interpreter. The pop is on normal return, as in ai_call_original.
pub fn call(original: Option<Run>, exec: Opaque) {
    if !enabled()
        || original.map_or(0, |f| f as usize) != exec_state::function::RUN.entry().value()
        || !same(c_api::current_frame(), exec)
    {
        return original.expect("ai_call_original callback")(exec);
    }
    let dispatch = Dispatch {
        previous: c_api::current_dispatch(),
        owner: c_api::current_frame(),
        consumed: x4::Cell::new(0),
        padding: 0,
    };
    let at = c_api::address_of(&dispatch);
    c_api::set_dispatch(at);
    original.expect("AI interpreter")(exec);
    if c_api::current_dispatch() != at || dispatch.consumed.get() == 0 {
        c_api::failure();
    }
    c_api::set_dispatch(dispatch.previous);
}

/// X4's interpreter with the optional dispatch marker, including calls that have no fixture owner.
pub extern "C" fn run(exec: Opaque) {
    call(Some(exec_state::function::RUN.as_c_fn::<Run>()), exec);
}
