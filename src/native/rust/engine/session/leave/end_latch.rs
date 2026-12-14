//! The game's end, latched: X4's teardown seen at the frame wait, a module state of 2 or 3, or another universe
//! (leave_watch, leave_due).
use x4::c::Opaque;
use x4::data::universe;
use x4::{Address, Ordering, Row, image};

use super::c_api::{issued_tick, mark_left, note_write, session_playing, world_going};
use super::module_read;
use super::state::STATE;
use super::types::{NOTE_BYTES, STATE_ENDED, STATE_ENDED_NEXT};

/// The main thread's frame wait: X4's teardown flag is down again when the frame ends, so it is latched here
/// (leave_watch).
pub fn watch() {
    if STATE.went.load(Ordering::SeqCst) == 0 && session_playing() && world_going() {
        STATE.went.swap(1, Ordering::SeqCst);
    }
}

/// The frame hook, first: true when X4 ends the game or has ended it; the EXIT_NOTE line once said (leave_due).
pub fn due() -> bool {
    if !session_playing() {
        return false;
    }
    let universe = match image::address(universe::global::INSTANCE.rva).read::<Address>() {
        Some(now) => Opaque::of_value(now.value()),
        None => STATE.universe.get(),
    };
    if STATE.universe.get().is_null() {
        STATE.universe.set(universe);
    }
    let gone = STATE.went.load(Ordering::SeqCst) != 0 || world_going() || universe != STATE.universe.get();
    let state = module_read::state();
    if !gone && state != STATE_ENDED && state != STATE_ENDED_NEXT {
        return false;
    }
    mark_left();
    let mut line = [0u8; NOTE_BYTES];
    let mut row = Row::begin(&mut line);
    row.append_text("[X4LAN] NATIVE_GATE EXIT_NOTE what=left tick=").append_u64(issued_tick());
    row.append_text(" state=").append_uint(state);
    row.append_text(" world=").append_text(if gone { "gone" } else { "whole" }).append_text("\r\n");
    let n = row.length();
    if n > 0 && (n as usize) < NOTE_BYTES {
        note_write(&line[..n as usize]);
    }
    true
}
