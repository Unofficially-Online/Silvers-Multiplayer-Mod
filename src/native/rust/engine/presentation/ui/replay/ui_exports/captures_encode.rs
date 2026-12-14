//! A relayed call's record from the common handler's frame (ux_encode): the export's index (16 bits, little
//! endian), then per kind letter its argument: U a UniverseID as its portable key, s a text (length byte, 255 for
//! NULL, then the bytes), b 1 byte, i and f 4, q and d 8.
use core::ffi::c_uint;

use x4::Address;

use super::c_api;
use super::state::{STATE, bump};
use super::types::{
    FLOAT_HOME_BYTES, FLOAT_HOMES_AT, INTEGER_HOMES, KINDS, REGISTER_ARGS, STACK_ARGS_AT, STRING,
};

/// The length byte of a NULL text (C's hex ff).
const NULL_TEXT: u8 = 255;

/// Where argument `i` lies in the frame when it is not in a register (C's stack offset plus 8 per argument past the fourth).
fn stack_arg_at(i: usize) -> usize {
    STACK_ARGS_AT + 8 * (i - REGISTER_ARGS)
}

/// Argument `i` as an integer argument: rcx, rdx, r8, r9, then the stack (ux_arg_int).
fn read_integer_arg(frame: Address, i: usize) -> u64 {
    let at = if i < REGISTER_ARGS { INTEGER_HOMES[i] } else { stack_arg_at(i) };
    frame.offset(at).load_plain::<u64>()
}

/// Argument `i` as a float argument: xmm0..3, then the stack (ux_arg_float).
fn read_float_arg(frame: Address, i: usize) -> u64 {
    let at = if i < REGISTER_ARGS { FLOAT_HOMES_AT + FLOAT_HOME_BYTES * i } else { stack_arg_at(i) };
    frame.offset(at).load_plain::<u64>()
}

/// The portable key of a runtime ID: the tests' substitute, else world_identity_key (ux_portable_default).
fn portable_key(runtime: u64) -> u64 {
    match STATE.portable_fn.get() {
        Some(portable) => portable(runtime),
        None => {
            let mut class: c_uint = 0;
            c_api::identity_key(runtime, &mut class)
        }
    }
}

/// The length of the text at `text`, counting at most STRING + 1 bytes (C's bounded loop).
fn text_length(text: Address) -> usize {
    let mut length = 0;
    while length <= STRING && text.offset(length).load_plain::<u8>() != 0 {
        length += 1;
    }
    length
}

/// The bytes an argument of kind `kind` takes in the record (b 1, i and f 4, else 8).
fn kind_bytes(kind: u8) -> usize {
    match kind {
        b'b' => 1,
        b'i' | b'f' => 4,
        _ => 8,
    }
}

/// The record of a call of hooked export `index` into `out` (RECORD bytes); its length, 0 when the call cannot be
/// carried (an object without a portable key, a text or record too long: each counted).
pub fn encode(index: u32, frame: Address, out: &mut [u8]) -> u32 {
    let i_export = index as usize;
    let mut n = 0usize;
    out[n] = index as u8;
    n += 1;
    out[n] = (index >> 8) as u8;
    n += 1;
    // a kind string always ends in a NUL within its KINDS + 1 bytes (set_relay)
    for i in 0..=KINDS {
        let kind = STATE.kinds.at2(i_export, i) as u8;
        if kind == 0 {
            break;
        }
        let mut value =
            if kind == b'f' || kind == b'd' { read_float_arg(frame, i) } else { read_integer_arg(frame, i) };
        if kind == b'U' {
            let key = if value != 0 { portable_key(value) } else { 0 };
            if value != 0 && key == 0 {
                bump(&STATE.unportable);
                return 0;
            }
            value = key;
        }
        if kind == b's' {
            let text = c_api::address_of(value);
            let length = if value == 0 { 0 } else { text_length(text) };
            if length > STRING || n + 1 + length > out.len() {
                bump(&STATE.too_long);
                return 0;
            }
            out[n] = if value == 0 { NULL_TEXT } else { length as u8 };
            n += 1;
            for j in 0..length {
                out[n + j] = text.offset(j).load_plain::<u8>();
            }
            n += length;
            continue;
        }
        let bytes = kind_bytes(kind);
        if n + bytes > out.len() {
            bump(&STATE.too_long);
            return 0;
        }
        out[n..n + bytes].copy_from_slice(&value.to_le_bytes()[..bytes]);
        n += bytes;
    }
    n as u32
}
