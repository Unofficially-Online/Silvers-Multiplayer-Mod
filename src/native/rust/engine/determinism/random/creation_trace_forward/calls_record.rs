//! The record calls around one hooked call, each keeping the thread's last error as X4 left it (C's
//! creation_call_begin, creation_call_end and creation_call_abort): X4's code after the call may read it.
use x4::os::{last_error, set_last_error};

use super::c_api;

/// Opens the trace record of a call of `kind` from `caller` with its arguments; its index (0: not traced).
pub fn begin(kind: u32, caller: usize, args: &[u64]) -> u32 {
    let error = last_error();
    let index = c_api::enter(kind, caller, args);
    set_last_error(error);
    index
}

/// Closes record `index` with the call's answer, `answer` saying how it holds it (types::answer).
pub fn end(index: u32, result: u64, answer: u32) {
    let error = last_error();
    c_api::leave(index, result, answer);
    set_last_error(error);
}

/// Aborts record `index` when X4's original unwound (nothing for an untraced call).
pub fn abort(index: u32) {
    if index == 0 {
        return;
    }
    let error = last_error();
    c_api::abort(index);
    set_last_error(error);
}
