//! X4's entry into SpeakNextLine through our thunk: the call's return RVA, X4's own SpeakNextLine through the
//! slot's copied prologue, the thread's RNG word.
use x4::c::Opaque;
use x4::data::image as x4_image;
use x4::{Address, image};

use super::c_api;
use super::speak_observe::speak_observe;
use super::types::{SPEAK_THUNK, SpeakFn};

/// The return address as a 9.00 RVA, 0 outside the image (C's `ret >= base && ret < X4B(base, END) ? X4RB : 0`).
pub fn caller_rva(back: Address) -> u64 {
    let base = image::base() as usize;
    let end = image::address(x4_image::rva::END).value();
    if back.value() >= base && back.value() < end { image::rva900_of(back) as u64 } else { 0 }
}

/// SpeakNextLine of `object`, entered from `back` (C's npc_speak_run).
pub fn speak_enter(object: Opaque, back: Address) {
    let original = SPEAK_THUNK.original::<SpeakFn>().expect("npc_speak thunk slot 1152");
    speak_observe(original, object, c_api::interrupt_rng(), caller_rva(back));
}
