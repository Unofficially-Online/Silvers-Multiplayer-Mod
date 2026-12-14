//! Check each kind of recipe before the writer touches its output.
use super::super::thunk_page::MAX_SLOT_BYTES;
use super::c_api;
use super::types::{
    DEADLINE, JUMP, NESTED, PAIR, POINTER, READY, ROTATION_FORWARD, Recipe, TRAMPOLINE, UNWIND_PAIR,
    UNWIND_TRAMPOLINE,
};

/// Length of the absolute jump in a dispatch entry.
const JUMP_BYTES: u32 = 14;
/// A return that carries unwind information uses the shorter register jump.
const RETURN_BYTES: u32 = 13;
/// Fixed space for each of the two NPC callbacks.
const NPC_BYTES: u32 = 320;

/// A pair's dispatch entry must come after the return and fit in the slot.
fn dispatch_fits(r: &Recipe, end: u32) -> bool {
    r.dispatch >= end && r.dispatch <= r.size.wrapping_sub(JUMP_BYTES)
}

/// The copied prefix and normal return must fit before any dispatch entry.
fn ordinary(r: &Recipe) -> bool {
    if r.prefix_size == 0 || r.prefix_size as usize > r.prefix.len() {
        return false;
    }
    let end = r.prefix_size + JUMP_BYTES;
    end <= r.size && (r.kind != PAIR || dispatch_fits(r, end))
}

/// The unwind record must follow the return without overlapping either end of a dispatch entry.
fn with_unwind(r: &Recipe) -> bool {
    let Some(info) = c_api::unwind(r.offset) else {
        return false;
    };
    if r.prefix_size != info.prefix_size || r.prefix_size as usize > r.prefix.len() {
        return false;
    }
    let end = r.prefix_size + RETURN_BYTES;
    if info.info_offset < end || info.info_offset > r.size || info.info_size > r.size - info.info_offset {
        return false;
    }
    r.kind != UNWIND_PAIR
        || (dispatch_fits(r, end)
            && (r.dispatch.wrapping_add(JUMP_BYTES) <= info.info_offset
                || r.dispatch >= info.info_offset + info.info_size))
}

/// The slot reserves the space its kind needs, including any unwind and dispatch records.
pub fn valid(r: &Recipe) -> bool {
    if r.size == 0 || r.size as usize > MAX_SLOT_BYTES {
        return false;
    }
    match r.kind {
        JUMP => r.size >= JUMP_BYTES,
        POINTER => r.size >= 8,
        TRAMPOLINE | PAIR => ordinary(r),
        UNWIND_TRAMPOLINE | UNWIND_PAIR => with_unwind(r),
        NESTED => r.size >= 17,
        ROTATION_FORWARD => r.size >= 20,
        DEADLINE | READY => r.size == NPC_BYTES,
        _ => false,
    }
}
