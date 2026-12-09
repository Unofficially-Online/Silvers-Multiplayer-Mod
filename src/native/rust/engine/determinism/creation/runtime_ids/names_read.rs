//! The name an allocation's row carries: an MD cue instance's static cue, an AI script context's script ("ai.<name>"),
//! read from the frame that makes it, each std::string read without trusting it.
use x4::Address;
use x4::c::c_char;
use x4::data::{ai_script, ai_script_context, md_cue, script_event_handler, string};

use super::c_api;
use super::pins_verify;
use super::types::{CUE, CUE_SANE};

/// The register of a frame: rsi.
pub const REGISTER_RSI: i32 = 0;
/// The register of a frame: rdi.
pub const REGISTER_RDI: i32 = 2;
/// The prefix of an AI script's name.
const AI_PREFIX: &[u8; 3] = b"ai.";

/// Whether a name's byte is one of [A-Za-z0-9_.$].
fn name_byte(c: u8) -> bool {
    c.is_ascii_alphanumeric() || c == b'_' || c == b'.' || c == b'$'
}

/// The std::string at `string` into `out` NUL-terminated, cut to out's length less one; empty when unreadable or
/// not a name (C's rid_name_at).
pub fn name_at(string: Address, out: &mut [c_char]) {
    out[0] = 0;
    if string.is_null() || out.len() < 2 {
        return;
    }
    let mut text = [0u8; string::proposed::INLINE_CAPACITY_10 as usize];
    if !string.read_into(&mut text) {
        return;
    }
    let (Some(size), Some(cap)) = (
        string.offset(string::proposed::SIZE).read::<u64>(),
        string.offset(string::proposed::CAPACITY).read::<u64>(),
    ) else {
        return;
    };
    if size == 0 || size >= CUE_SANE || size > cap {
        return;
    }
    let size = size.min(out.len() as u64 - 1) as usize;
    let mut bytes = [0u8; CUE];
    let bytes = &mut bytes[..size];
    if cap > u64::from(string::proposed::INLINE_CAPACITY) {
        let Some(at) = string.read::<Address>() else {
            out[0] = 0;
            return;
        };
        if at.is_null() || !at.read_into(bytes) {
            out[0] = 0;
            return;
        }
    } else {
        bytes.copy_from_slice(&text[..size]);
    }
    for (to, &byte) in out.iter_mut().zip(bytes.iter()) {
        *to = byte as c_char;
    }
    out[size] = 0;
    if !bytes.iter().all(|&c| name_byte(c)) {
        out[0] = 0;
    }
}

/// A static MD cue's name (C's rid_cue_of_static).
pub fn cue_of_static(cue: Address, out: &mut [c_char; CUE]) {
    let at = if cue.is_null() { cue } else { cue.offset(md_cue::proposed::NAME) };
    name_at(at, out);
}

/// An AI script's name as "ai.<name>"; empty when it has none (C's rid_ai_of_script).
pub fn ai_of_script(script: Address, out: &mut [c_char; CUE]) {
    out[0] = 0;
    if script.is_null() {
        return;
    }
    name_at(script.offset(ai_script::NAME), &mut out[AI_PREFIX.len()..]);
    if out[AI_PREFIX.len()] != 0 {
        for (to, &byte) in out.iter_mut().zip(AI_PREFIX.iter()) {
            *to = byte as c_char;
        }
    } else {
        out[0] = 0;
    }
}

/// Cue_CreateInstance's frame: its rdi is the static cue (C's rid_cue_name).
pub fn cue_name(out: &mut [c_char; CUE]) {
    out[0] = 0;
    let mut rdi = 0u64;
    if pins_verify::cue_pins()
        && c_api::frame_register_at(md_cue::proposed::CREATE_INSTANCE_HANDLER_RETURN, REGISTER_RDI, &mut rdi)
            != 0
    {
        cue_of_static(Address::new(rdi as usize), out);
    }
}

/// AIScriptContext's constructor's frame: its rsi is the AI script (C's rid_ai_name).
pub fn ai_name(out: &mut [c_char; CUE]) {
    out[0] = 0;
    let mut rsi = 0u64;
    if pins_verify::ai_pins()
        && c_api::frame_register_at(
            ai_script_context::proposed::CONSTRUCT_HANDLER_RETURN,
            REGISTER_RSI,
            &mut rsi,
        ) != 0
    {
        ai_of_script(Address::new(rsi as usize), out);
    }
}

/// A stack that creates an MD cue instance (the first two frames; C's rid_is_cue).
pub fn is_cue(frames: &[u32]) -> bool {
    frames.len() >= 2
        && frames[0] == script_event_handler::proposed::rva::ASSIGN_RETURN
        && frames[1] == md_cue::proposed::CREATE_INSTANCE_HANDLER_RETURN
}

/// A stack that creates an AI script context (C's rid_is_ai).
pub fn is_ai(frames: &[u32]) -> bool {
    frames.len() >= 2
        && frames[0] == script_event_handler::proposed::rva::ASSIGN_RETURN
        && frames[1] == ai_script_context::proposed::CONSTRUCT_HANDLER_RETURN
}
