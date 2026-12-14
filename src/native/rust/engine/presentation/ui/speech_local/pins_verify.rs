//! The pins of the code the line hooks change, in the image or a C test's stand-in at `base`: the subtitle picker,
//! the cut with the walk's acceptance and climb, the request's first walk.
use x4::data::entity_speak_data as speak;
use x4::{Address, image, mem};

use super::c_api;

/// The call's opcode written over the cut site (an x86 instruction byte, not an X4 number).
const CALL_OPCODE: u8 = 0xe8;
/// The bytes of a call rel32.
const CALL_BYTES: u32 = 5;

/// The picker's body and its first five bytes are X4's (C: spl_pick_pins).
pub fn pick(base: Address) -> bool {
    c_api::pick_hash_ok(base) && c_api::pick_head_ok(base)
}

/// The cut, the walk's acceptance, and the climb with X4's call at the site (also while ours is there)
/// (C: spl_cut_pins).
pub fn cut(base: Address) -> bool {
    let next_block = speak::proposed::REQUEST_CUT_NEXT_BLOCK;
    let site = speak::proposed::site::REQUEST_CUT_CALL_SITE.rva;
    let mut next = image::bytes_in::<{ c_api::CUT_NEXT_BYTES }>(base, next_block);
    let call = (site - next_block) as usize;
    let target = speak::proposed::function::CUT.rva;
    // X4D(SPL_CUT, SPL_CUT_SITE + 5): the call's displacement in the running build
    let rel = (image::rva(target) as i64 - image::rva(site + CALL_BYTES) as i64) as i32;
    next[call] = CALL_OPCODE;
    next[call + 1..call + CALL_BYTES as usize].copy_from_slice(&rel.to_le_bytes());
    c_api::cut_hash_ok(base)
        && c_api::cut_walk_hash_ok(base)
        && mem::hash_ok_c(&next, c_api::cut_next_sha().as_ptr())
}

/// The request's first walk (C: spl_first_pins).
pub fn first(base: Address) -> bool {
    c_api::first_walk_hash_ok(base)
}
