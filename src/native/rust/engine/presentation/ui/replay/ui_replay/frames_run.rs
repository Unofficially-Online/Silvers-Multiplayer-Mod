//! The tick's frame: every slot's staged section hashed into the receipt and its native events applied (slot 1
//! canonical, slot k inside its scope, a fault stops the replay), the Lua-run events handed to the probe's frame
//! and their results hashed (C's ui_replay/frame.h).
use x4::guard::{self, Filter};
use x4::{CText, Ordering, Row};

use super::c_api::{self, Why};
use super::natives_apply;
use super::state::STATE;
use super::types::{DOMAIN, EVENT_MAX, HEAD, PILOT_SLOTS, RING, Staged, op};

/// FNV-1a 64 of `bytes` from `hash` (players/input/pilot_stock's pstk_fnv).
fn fnv(bytes: &[u8], mut hash: u64) -> u64 {
    for &byte in bytes {
        hash ^= u64::from(byte);
        hash = hash.wrapping_mul(0x0000_0100_0000_01b3);
    }
    hash
}

/// The lowercase hex of `bytes` into `out`, 0-terminated (players/input's pilot_hex).
fn hex_of(bytes: &[u8], out: &mut [u8]) {
    const DIGITS: &[u8; 16] = b"0123456789abcdef";
    for (i, &byte) in bytes.iter().enumerate() {
        out[2 * i] = DIGITS[usize::from(byte >> 4)];
        out[2 * i + 1] = DIGITS[usize::from(byte & 15)];
    }
    out[2 * bytes.len()] = 0;
}

/// Slot k's staged section for `tick`, if one is there.
fn staged_at(k: usize, tick: u64) -> Option<Staged> {
    let entry = STATE.ring.at2(k - 1, (tick % RING as u64) as usize);
    (entry.present != 0 && entry.tick == tick).then_some(entry)
}

/// Whether a section holds a native event (C's uirep_has_native).
fn has_native(entry: &Staged) -> bool {
    let mut at = HEAD;
    for _ in 0..entry.bytes[3] {
        if u32::from(entry.bytes[at]) < op::LUA_FIRST {
            return true;
        }
        at += 2 + usize::from(entry.bytes[at + 1]);
    }
    false
}

/// The tick's frame (C's uirep_frame_run): false = stop with `why` set.
fn frame_run(tick: u64, why: Why) -> bool {
    STATE.frame_tick.set(tick);
    STATE.frame_events.set(0);
    STATE.frame_hash.set(0);
    for k in 1..=PILOT_SLOTS {
        let Some(entry) = staged_at(k, tick) else {
            continue;
        };
        STATE.frame_events.set(STATE.frame_events.get().wrapping_add(u32::from(entry.bytes[3])));
        let seed = STATE.frame_hash.get() ^ DOMAIN.wrapping_add(k as u64);
        STATE.frame_hash.set(fnv(&entry.bytes[..entry.length as usize], seed));
        if !has_native(&entry) {
            continue;
        }
        if c_api::death_armed() && (c_api::death_mask() >> (k - 1)) & 1 != 0 {
            // no ship: the hash stays, nothing applies
            STATE.stale.fetch_add(1, Ordering::SeqCst);
            continue;
        }
        let slot = k as u32;
        let scoped = slot >= 2;
        if scoped && !c_api::x4_enter(slot) {
            why.set(CText::of(c"ui_scope"));
            return false;
        }
        STATE.replaying.swap(1, Ordering::SeqCst);
        let ran = guard::catch(Filter::AccessViolation, || natives_apply::run_section(slot, &entry, why));
        STATE.replaying.swap(0, Ordering::SeqCst);
        let left = !scoped || c_api::x4_leave(slot);
        match ran {
            Err(_) => {
                why.set(CText::of(c"ui_fault"));
                return false;
            }
            Ok(_) if !left => {
                why.set(CText::of(c"ui_scope_leave"));
                return false;
            }
            Ok(false) => return false,
            Ok(true) => {}
        }
    }
    true
}

/// The tick's frame, or the replay's stop with the reason (C's uirep_frame).
pub fn frame(tick: u64, why: Why) -> bool {
    frame_run(tick, why) || c_api::fail(why)
}

/// The Lua-run events of this tick for the probe's frame, "slot:op:hex;..." into `out` (C's uirep_lua_events):
/// the length, -1 when they do not fit. Each slot's section is taken (no longer present) once read.
pub fn lua_events(tick: u64, out: &mut [u8]) -> i32 {
    let capacity = out.len();
    let mut n = 0usize;
    for k in 1..=PILOT_SLOTS {
        let Some(mut entry) = staged_at(k, tick) else {
            continue;
        };
        let mut at = HEAD;
        for _ in 0..entry.bytes[3] {
            let (code, length) = (u32::from(entry.bytes[at]), usize::from(entry.bytes[at + 1]));
            if code >= op::LUA_FIRST {
                let mut hex = [0u8; 2 * EVENT_MAX + 1];
                hex_of(&entry.bytes[at + 2..at + 2 + length], &mut hex);
                let mut piece = Row::begin(&mut out[n..]);
                piece.append_text(if n != 0 { ";" } else { "" }).append_uint(k as u32).append_text(":");
                piece.append_uint(code).append_text(":").append_chars(&hex);
                let more = piece.length();
                if more < 0 || more as usize >= capacity - n {
                    return -1;
                }
                n += more as usize;
                STATE.applied_lua.fetch_add(1, Ordering::SeqCst);
            }
            at += 2 + length;
        }
        entry.present = 0;
        STATE.ring.set_at2(k - 1, (tick % RING as u64) as usize, entry);
    }
    n as i32
}

/// One Lua-run event's result into the tick's results hash (C's uirep_result).
pub fn result(tick: u64, ok: bool) {
    if STATE.results_tick.get() != tick {
        STATE.results_tick.set(tick);
        STATE.results_hash.set(0);
    }
    STATE.results_hash.set(fnv(&[u8::from(ok)], STATE.results_hash.get() ^ DOMAIN));
    if !ok {
        STATE.lua_errors.fetch_add(1, Ordering::SeqCst);
    }
}
