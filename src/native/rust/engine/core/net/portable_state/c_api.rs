//! Checked C layouts and the native writer cursor shared with the standalone encoder tests.
use core::ffi::c_void;
use x4::Cell;
use x4::c::{c_char, c_int, c_uint, flag, get, refer, slice, slice_mut};

use super::frame_encode;
use super::types::{ACTORS, Actor, Bank, CAPACITY, COVERAGE, Frame};
use super::values_write::{Writer, finite32, finite64};

/// C-owned output buffer and mutable append position.
#[repr(C)]
pub struct Cursor {
    /// Beginning of the caller's byte buffer.
    data: *mut u8,
    /// Writable size in bytes.
    capacity: usize,
    /// Bytes already present.
    length: Cell<usize>,
    /// Nonzero once an append failed.
    failed: Cell<c_int>,
}

/// Only the length and sticky failure flag can change in the caller's writer.
fn write(cursor: *mut Cursor, emit: impl FnOnce(&mut Writer<'_>)) {
    let cursor = refer(cursor).expect("portable writer");
    let mut writer = Writer {
        bytes: slice_mut(cursor.data, cursor.capacity),
        capacity: cursor.capacity,
        length: cursor.length.get(),
        failed: cursor.failed.get() != 0,
    };
    emit(&mut writer);
    if writer.length != cursor.length.get() {
        cursor.length.set(writer.length);
    }
    if writer.failed {
        cursor.failed.set(1);
    }
}

/// Reject an excessive length before reading even the first byte of the source.
fn copy(writer: &mut Writer<'_>, data: *const c_void, size: usize) {
    if !writer.room(size) {
        writer.failed = true;
        return;
    }
    assert!(size == 0 || !data.is_null(), "portable bytes");
    writer.append(slice(data.cast(), size));
}

/// Both encoders reject missing inputs and outputs before inspecting any record fields.
fn encode<T>(item: *const T, out: *mut u8, capacity: usize, emit: fn(&T, &mut [u8]) -> usize) -> usize {
    if item.is_null() || out.is_null() {
        return 0;
    }
    emit(refer(item).expect("portable record"), slice_mut(out, capacity))
}

x4::c_api! {
    module "core/net/portable_state" prefix x4pstate;
    functions {
        fn portable_bytes(w: *mut Cursor, data: *const c_void, size: usize) =
            write(w, |writer| copy(writer, data, size));
        fn portable_integer(w: *mut Cursor, value: u64, size: c_uint) =
            write(w, |writer| writer.integer(value, size as usize));
        fn portable_finite32(bits: u32) -> c_int = flag(finite32(bits));
        fn portable_finite64(bits: u64, nonnegative: c_int) -> c_int = flag(finite64(bits, nonnegative != 0));
        fn portable_identifier(w: *mut Cursor, value: *const c_char) = {
            assert!(!value.is_null(), "portable identifier");
            write(w, |writer| writer.identifier(|i| get(value.wrapping_add(i)) as u8));
        };
        fn portable_encode_bank(w: *mut Cursor, bank: *const Bank) =
            write(w, |writer| writer.bank(refer(bank).expect("portable bank")));
        fn portable_encode_actor(actor: *const Actor, out: *mut u8, capacity: usize) -> usize =
            encode(actor, out, capacity, frame_encode::actor);
        fn portable_encode_frame(frame: *const Frame, out: *mut u8, capacity: usize) -> usize =
            encode(frame, out, capacity, frame_encode::encode);
    }
    constants {
        PORTABLE_ACTORS = ACTORS;
        PORTABLE_FRAME_CAPACITY = CAPACITY;
        PORTABLE_COVERAGE = COVERAGE;
    }
    layouts {
        type portable_bank = Bank { transform: transform, refs: refs };
        type portable_actor = Actor {
            saved: saved, parent: parent, hull: hull, fixture_slot: fixture_slot, present: present,
            kind: kind, controller: controller, coverage: coverage, macro: macro_name, owner: owner,
            active: active, other: other
        };
        type portable_frame = Frame {
            contract: contract, tick: tick, game: game, calls: calls, returns: returns,
            receipt_tick: receipt_tick, commands: commands, actors: actors
        };
        type portable_writer = Cursor { data: data, capacity: capacity, length: length, failed: failed };
    }
}
