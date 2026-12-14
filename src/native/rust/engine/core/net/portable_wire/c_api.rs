//! C packet boundaries. Test units include this module on its own as well as through the gate.
use x4::Row;
use x4::c::{c_char, c_int, c_uint, flag, get, put, slice};

use super::types::{FRAME_MAX, Identity, LAST_TICK, PACKET_MAX, REPLY_BYTES, Reply};
use super::{packets_write, replies_decode};
use crate::core::net::wire::is_hex_digit;

/// A bad digit ends the read before the next byte, including the final NUL check.
fn hex<'a>(at: *const c_char, size: usize) -> Option<&'a [u8]> {
    if at.is_null() {
        return None;
    }
    let bytes = at.cast::<u8>();
    for i in 0..size {
        if !is_hex_digit(get(bytes.wrapping_add(i))) {
            return None;
        }
    }
    (get(bytes.wrapping_add(size)) == 0).then(|| slice(bytes, size))
}

/// Validate the token before the slot, even for a slot outside the fixture.
fn identity<'a>(token: *const c_char, slot: u32) -> Option<Identity<'a>> {
    let token = hex(token, 32)?;
    matches!(slot, 1 | 2).then_some(Identity { token, slot })
}

/// Construct the writer only for a valid packet, when C would call snprintf.
fn output<'a>(out: *mut c_char, capacity: usize) -> Row<'a> {
    assert!(capacity == 0 || !out.is_null(), "portable packet output");
    Row::begin_c(out, capacity)
}

/// Compare only as far as the selected platform, then check the hashes in wire order.
fn hello(
    out: *mut c_char,
    capacity: usize,
    who: Option<Identity<'_>>,
    platform: *const c_char,
    hashes: [*const c_char; 4],
) -> Option<i32> {
    let who = who?;
    if platform.is_null() {
        return None;
    }
    for (i, &byte) in who.platform().iter().chain([0].iter()).enumerate() {
        if get(platform.cast::<u8>().wrapping_add(i)) != byte {
            return None;
        }
    }
    let [exe, agent, contract, schema] = hashes;
    let digests = [hex(exe, 64)?, hex(agent, 64)?, hex(contract, 64)?, hex(schema, 64)?];
    let mut row = output(out, capacity);
    packets_write::hello(&mut row, &who, digests);
    Some(row.end())
}

/// The diagnostic comes before the byte pointer and length checks.
fn state(
    out: *mut c_char,
    capacity: usize,
    who: Option<Identity<'_>>,
    real: u64,
    diagnostic: *const c_char,
    frame: *const u8,
    length: usize,
) -> Option<i32> {
    let who = who?;
    let diagnostic = hex(diagnostic, 64)?;
    if frame.is_null() || !(1..=FRAME_MAX).contains(&length) {
        return None;
    }
    let mut row = output(out, capacity);
    Some(packets_write::state(&mut row, &who, real, diagnostic, length, |i| get(frame.wrapping_add(i))))
}

/// On failure neither the input cursor nor the caller's number is changed.
fn number(cursor: *mut *const c_char, value: *mut u32) -> bool {
    assert!(!cursor.is_null(), "portable cursor");
    let text = get(cursor);
    assert!(!text.is_null(), "portable decimal");
    let Some((n, used)) = replies_decode::number(|i| get(text.cast::<u8>().wrapping_add(i))) else {
        return false;
    };
    put(cursor, text.wrapping_add(used));
    assert!(!value.is_null(), "portable number");
    put(value, n);
    true
}

/// An invalid envelope is ignored without touching the packet.
fn reply(
    packet: *const c_char,
    length: usize,
    who: Option<Identity<'_>>,
    tick: u32,
    limit: u32,
    draining: bool,
) -> Reply {
    let Some(who) = who else { return Reply::Ignore };
    if tick > limit
        || !(1..=LAST_TICK).contains(&limit)
        || packet.is_null()
        || !(1..REPLY_BYTES).contains(&length)
    {
        return Reply::Ignore;
    }
    replies_decode::decode(slice(packet.cast(), length), &who, tick, limit, draining)
}

x4::c_api! {
    module "core/net/portable_wire" prefix x4pwire;
    functions {
        fn pw_hex(text: *const c_char, size: c_uint) -> c_int = flag(hex(text, size as usize).is_some());
        fn pw_identity(token: *const c_char, slot: c_uint) -> c_int = flag(identity(token, slot).is_some());
        fn pw_length(n: c_int, capacity: usize) -> c_int =
            if n > 0 && (n as usize) < capacity { n } else { 0 };
        fn pw_hello(out: *mut c_char, capacity: usize, token: *const c_char, slot: c_uint,
                    platform: *const c_char, exe: *const c_char, agent: *const c_char,
                    contract: *const c_char, schema: *const c_char) -> c_int =
            hello(out, capacity, identity(token, slot), platform, [exe, agent, contract, schema])
                .unwrap_or(0);
        fn pw_state(out: *mut c_char, capacity: usize, token: *const c_char, slot: c_uint, real: u64,
                    diagnostic: *const c_char, frame: *const u8, length: usize) -> c_int =
            state(out, capacity, identity(token, slot), real, diagnostic, frame, length)
                .unwrap_or(0);
        fn pw_done(out: *mut c_char, capacity: usize, token: *const c_char, slot: c_uint,
                   tick: c_uint, calls: c_uint, returns: c_uint, restored: c_uint) -> c_int = {
            if let Some(who) = identity(token, slot)
                && tick <= LAST_TICK && calls <= LAST_TICK + 1 && returns <= LAST_TICK + 1 && restored <= 1
            {
                let mut row = output(out, capacity);
                packets_write::done(&mut row, &who, [tick, calls, returns, restored]);
                row.end()
            } else {
                0
            }
        };
        fn pw_number(cursor: *mut *const c_char, value: *mut c_uint) -> c_int = flag(number(cursor, value));
        fn pw_reply(packet: *const c_char, length: usize, token: *const c_char, slot: c_uint,
                    tick: c_uint, limit: c_uint, draining: c_int) -> c_int =
            reply(packet, length, identity(token, slot), tick, limit, draining != 0) as i32;
    }
    constants {
        PORTABLE_WIRE_FRAME_MAX = FRAME_MAX;
        PORTABLE_WIRE_PACKET_MAX = PACKET_MAX;
        PW_INVALID = Reply::Invalid as i32;
        PW_IGNORE = Reply::Ignore as i32;
        PW_GO = Reply::Go as i32;
        PW_STOP = Reply::Stop as i32;
        PW_FAILED = Reply::Failed as i32;
        PW_CLOSED = Reply::Closed as i32;
    }
}
