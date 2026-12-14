//! Give an overlay and an idle draw independent streams, preserving the simulation caller's word.
use x4::c::Word;
use x4::guard;

use super::c_api as c;
use super::state::{bump, live, sync};
use super::types::LOOKS_DOMAIN;

/// Distinguish overlay from idle even if both draw at the same tick with the same caller.
pub fn seed(caller: u64, kind: u32) -> u64 {
    c::seed(LOOKS_DOMAIN, c::issued(), caller, u64::from(kind), 0, 0)
}

/// Count overlays which consume the word even when the call exits abnormally.
pub fn overlay(word: Option<Word<u64>>, call: impl FnOnce() -> u64) -> u64 {
    let Some(word) = word.filter(|_| sync() && live()) else {
        return call();
    };
    let caller = word.get();
    let start = seed(caller, 0);
    bump(&c::overlay_calls);
    word.set(start);
    guard::finally(call, || {
        if word.get() != start {
            bump(&c::overlay_drew);
        }
        word.set(caller);
    })
}

/// Count before deriving the idle word and always put the caller back.
pub fn idle(word: Option<Word<u64>>, call: impl FnOnce() -> f64) -> f64 {
    let Some(word) = word.filter(|_| sync() && live()) else {
        return call();
    };
    let caller = word.get();
    bump(&c::idle_calls);
    word.set(seed(caller, 1));
    guard::finally(call, || word.set(caller))
}
