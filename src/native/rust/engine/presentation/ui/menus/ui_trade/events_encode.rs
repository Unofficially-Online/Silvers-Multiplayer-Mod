//! A hooked call of this client's UI as one trade event: the export's index, then each argument by its spec
//! letter (I a subject reference, u/i a little-endian int32, b one byte 0/1, f the float's bits, s/z a length
//! byte and the text, z NULL as 0xff).
use x4::c::Opaque;

use super::c_api;
use super::types::{ARGS, EVENT_MAX, REF, STRING_MAX};

/// A little-endian 32-bit value into the first four bytes of `out` (uitrade_put32).
pub fn put32(out: &mut [u8], value: u32) {
    out[..4].copy_from_slice(&value.to_le_bytes());
}

/// The little-endian 32-bit value of the first four bytes of `input` (uitrade_get32).
pub fn get32(input: &[u8]) -> u32 {
    u32::from_le_bytes([input[0], input[1], input[2], input[3]])
}

/// The event of export `hook` called with `arguments` and `float`: its bytes and length, or why it is refused
/// ("unmapped", "string", "spec") (uitrade_hooked's encoding, in its order).
pub fn encode_call(
    hook: u32,
    arguments: &[u64; ARGS],
    float: f32,
    data: &mut [u8; EVENT_MAX],
) -> Result<usize, &'static core::ffi::CStr> {
    let spec = c_api::spec(hook);
    let mut n = 0usize;
    data[n] = hook as u8;
    n += 1;
    for (i, &letter) in spec.iter().enumerate() {
        let argument = if i < ARGS { arguments[i] } else { 0 };
        match letter {
            b'I' => {
                if argument == 0 || c_api::component_of(argument).is_null() || c_api::check_of(argument) == 0
                {
                    return Err(c"unmapped");
                }
                c_api::put_reference(&mut data[n..n + REF], argument);
                n += REF;
            }
            b'u' | b'i' => {
                put32(&mut data[n..], argument as u32);
                n += 4;
            }
            b'b' => {
                data[n] = u8::from(argument as u8 != 0);
                n += 1;
            }
            b'f' => {
                put32(&mut data[n..], float.to_bits());
                n += 4;
            }
            b's' | b'z' => {
                let text = c_api::caller_text(Opaque::of_value(argument as usize), STRING_MAX + 1);
                let Some(text) = text else {
                    if letter == b'z' {
                        data[n] = 0xff;
                        n += 1;
                        continue;
                    }
                    return Err(c"string");
                };
                if text.len() > STRING_MAX {
                    return Err(c"string");
                }
                data[n] = text.len() as u8;
                n += 1;
                data[n..n + text.len()].copy_from_slice(text);
                n += text.len();
            }
            _ => return Err(c"spec"),
        }
    }
    Ok(n)
}
