//! A trade event read back: an FFI event's length by its export's spec, the check of a received section's event,
//! and its subject (the first argument).
use super::c_api;
use super::types::{FAMILY_TRADE, HOOKS, LUA_GLOBALS, OP_LUA, REF, STRING_MAX};

/// The bytes an FFI event's arguments take in `data` (the event is `data[..n]`); 0 = not a valid event
/// (uitrade_length). `data` may run past `n` (the caller's buffer); nothing past `n` is read.
pub fn length(data: &[u8], n: usize) -> usize {
    if n == 0 || u32::from(data[0]) >= HOOKS {
        return 0;
    }
    let mut at = 1usize;
    for &letter in c_api::spec(u32::from(data[0])) {
        let mut need = match letter {
            b'I' => REF,
            b'b' => 1,
            b'u' | b'i' | b'f' => 4,
            _ => 0,
        };
        if letter == b's' || letter == b'z' {
            if at >= n {
                return 0;
            }
            if letter == b'z' && data[at] == 0xff {
                need = 1;
            } else if usize::from(data[at]) > STRING_MAX {
                return 0;
            } else {
                need = 1 + usize::from(data[at]);
            }
        }
        if need > n - at {
            return 0;
        }
        at += need;
        if letter == b'b' && data[at - 1] > 1 {
            return 0;
        }
    }
    at
}

/// A received section's trade event of any slot (each one's own faction pays) is valid; false = why "ui_trade"
/// (uitrade_event_ok).
pub fn event_ok(op: u32, data: &[u8]) -> bool {
    if c_api::families() & FAMILY_TRADE == 0 {
        return false;
    }
    if op == OP_LUA {
        return !(data.len() < 2 || data[0] == 0 || data[0] > LUA_GLOBALS);
    }
    length(data, data.len()) == data.len()
}

/// An FFI event's subject into `runtime`: 1 resolved, 0 gone (the same everywhere), -1 the identities differ or
/// the event does not decode (uitrade_subject).
pub fn subject(data: &[u8], n: usize, runtime: &mut u64) -> i32 {
    if length(data, n) != n || data.len() < 1 + REF {
        return -1;
    }
    c_api::resolve(&data[1..1 + REF], runtime)
}
