//! Watch the first network the joiner switches on, including the first object's state at each stage.
use x4::data::mass_traffic_object::proposed::{ON, RESTART};
use x4::{Address, os};

use super::c_api as c;
use super::types::{EVENTS, Event, WATCHED};

/// Stage immediately after a switch attempt, before marking the object.
const SWITCH: u8 = 1;
/// Stage before the native ready check.
pub const BEFORE: u8 = 2;
/// Stage with the ready result.
pub const AFTER: u8 = 3;
/// Stage after finding an eligible point.
pub const PASS: u8 = 4;
/// Stage at the gate's mass traffic join.
const JOIN: u8 = 5;

/// Only the first switched network is monitored.
pub fn watching(network: Address) -> bool {
    !c::watched().is_null() && c::watched() == network
}

/// Reserve the event before reading either flag. Missing bytes are reported as nine.
pub fn note(stage: u8, ready: u8) {
    if c::watch_len.get() == 0 {
        return;
    }
    let at = c::reserve_event().wrapping_sub(1);
    if at >= EVENTS {
        return;
    }
    let on = c::watched_object(0).offset(ON).read().unwrap_or(9);
    let marked = c::watched_object(0).offset(RESTART).read().unwrap_or(9);
    let event = Event { tick: c::issued(), thread: os::thread_id(), stage, on, marked, ready };
    c::save_event(at, event);
}

/// The mass traffic callback samples the current issued tick, independent of its argument.
pub fn join() {
    if !c::watched().is_null() {
        note(JOIN, 0);
    }
}

/// Add an object on this network and arrange to sample it again at the gate's join.
pub fn switched(network: Address, object: Address) {
    if !c::watched().is_null() && c::watched() != network {
        return;
    }
    c::set_watched(network);
    if c::watch_len.get() < WATCHED {
        let next = c::watch_len.get();
        c::watch_len.set(next.wrapping_add(1));
        c::set_watched_object(next, object);
    }
    c::install_watch();
    note(SWITCH, 0);
}
