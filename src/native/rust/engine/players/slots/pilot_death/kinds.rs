//! Forward immediate player posts before X4 frees them and rewrite a successful cue's object in place.
use core::ffi::c_char;

use x4::c::Opaque;
use x4::data::{event_source, event_system, object_event_condition, value};
use x4::{Address, CText, Cell, Row, gate, image, patch};

use super::types::PLAYER_SLOTS;
use super::{c_api, x4_needs};

/// Signalled, wares added or removed, relation changed, and the player's answer.
pub const KINDS: u32 = 5;

/// The forwarded events' vtables, in KINDS' order (C's pvehk_now_kinds; the tests read it).
pub static NOW_KINDS: Cell<[u32; KINDS as usize]> = Cell::new([
    x4::data::object_signalled_event::global::VTABLE.rva,
    x4::data::inventory_wares_added_event::global::VTABLE.rva,
    x4::data::inventory_wares_removed_event::global::VTABLE.rva,
    x4::data::relation_changed_event::global::VTABLE.rva,
    x4_needs::FWD_ANSWER_EVENT,
]);

/// Compare only a readable, non-null vtable with the entries in C's table.
pub fn kind(event: Address) -> bool {
    if event.is_null() {
        return false;
    }
    let Some(table) = event.read::<Address>() else {
        return false;
    };
    !table.is_null()
        && (0..KINDS as usize).any(|i| table == image::address_in(c_api::native_base(), NOW_KINDS.at(i)))
}

/// Use the first player match, whether seated or not. Leave only a scope opened here.
fn forward(source: Address, event: Address, time: f64) {
    if c_api::now_installed() == 0
        || c_api::forward_on() == 0
        || source.is_null()
        || c_api::first_player().is_null()
        || source == c_api::first_player()
        || !gate::on_frame_thread()
        || !kind(event)
    {
        return;
    }
    let Some(k) = (2..=PLAYER_SLOTS).find(|&k| c_api::slot_player(k) == source) else {
        return;
    };
    let entered = c_api::now_enter(k) != 0;
    if c_api::scope_slot() == k {
        c_api::now_forward(k, event, time);
        c_api::now_forwarded_add();
    } else {
        c_api::now_unscoped_add();
    }
    if entered {
        c_api::scope_leave(k);
    }
}

/// Hand the original event to the observers even when forwarding was refused.
pub fn queue(source: Address, event: Address, entry: Opaque, time: f64, flag: u8) {
    forward(source, event, time);
    let send: extern "C" fn(Address, Address, Opaque, f64, u8) =
        c_api::now_test().as_c_fn().unwrap_or_else(|| {
            let rva = event_system::function::RECORD_FOR_OBSERVERS.rva;
            image::address_in(c_api::native_base(), rva).as_c_fn().expect("observer queue")
        });
    send(source, event, entry, time, flag);
}

/// X4's original condition in the current image.
fn original() -> Address {
    image::address_in(c_api::native_base(), object_event_condition::function::CHECK.rva)
}

/// Only rewrite the active forwarded event after X4 accepts the original object.
pub fn check(condition: Opaque, event: Address, values: Opaque, context: Opaque) -> u8 {
    let test: extern "C" fn(Opaque, Address, Opaque, Opaque) -> u8 =
        c_api::condition_test().as_c_fn().unwrap_or_else(|| original().as_c_fn().expect("object condition"));
    let answer = test(condition, event, values, context);
    if answer != 0
        && !event.is_null()
        && event == c_api::object_event()
        && c_api::object_to() != 0
        && gate::on_frame_thread()
    {
        let object = x4_needs::cue_object(event);
        let id = object.offset(value::SCRIPT_VALUE_PAYLOAD);
        if object.read::<u32>() == Some(value::TYPE_COMPONENT)
            && let Some(current) = id.read::<u64>()
            && current == c_api::object_from()
        {
            id.store_plain(c_api::object_to());
            c_api::object_rewritten_add();
        }
    }
    answer
}

/// Replace the single condition slot under temporary write permission, preserving a foreign entry.
pub fn swap(expected: Address, replacement: Address) -> bool {
    let table = image::address_in(c_api::native_base(), object_event_condition::global::VTABLE.rva);
    let slot = table.offset(object_event_condition::slot::CHECK_VSLOT.offset());
    patch::swap_entry(slot, expected, replacement)
}

/// PostEvent's immediate call in this build.
fn site() -> Address {
    image::address_in(c_api::native_base(), event_source::site::POST_EVENT_IMMEDIATE_CALL.rva)
}

/// Allocate the shared page before checking the pin, distinguishing a changed opcode from a refused call.
pub fn install_now() {
    if c_api::now_installed() != 0 {
        return;
    }
    if c_api::forward_on() == 0 {
        c_api::kinds_reason(CText::of(c"forward"));
    } else if c_api::page().is_null() && c_api::page_alloc().is_null() {
        c_api::kinds_reason(CText::of(c"page"));
    } else if c_api::now_pin() == 0 {
        c_api::kinds_reason(CText::of(c"post_pin"));
    } else if c_api::now_patch() != 0 {
        c_api::now_set(1);
    } else if site().load_plain::<u8>() != 0xe8 {
        c_api::kinds_reason(CText::of(c"post_site_not_call"));
    } else {
        c_api::kinds_reason(CText::of(c"post_site"));
    }
}

/// C's half-open comparisons also cover a zero-length input strictly inside the call.
pub fn overlaps(source: usize, bytes: usize) -> bool {
    if c_api::now_installed() == 0 || c_api::native_base().is_null() {
        return false;
    }
    let call = site();
    call.value() < source.wrapping_add(bytes) && call.offset(5).value() > source
}

/// Reconstruct only the bytes in the caller's copy, using the running build's displacement.
pub fn unpatch(source: usize, copy: Opaque, bytes: usize) {
    if !overlaps(source, bytes) {
        return;
    }
    let call = site();
    let queue = image::address_in(c_api::native_base(), event_system::function::RECORD_FOR_OBSERVERS.rva);
    let original = patch::call_bytes(patch::rel32(call, queue));
    for (i, byte) in original.into_iter().enumerate() {
        let at = call.offset(i).value();
        if at >= source && at < source.wrapping_add(bytes) {
            Address::new(copy.value()).offset(at - source).store_plain(byte);
        }
    }
}

/// Keep the installed flag until the post site is back.
pub fn restore_now() {
    if c_api::now_installed() != 0 && c_api::now_unpatch() != 0 {
        c_api::now_set(0);
    }
}

/// Pin the original check before attempting the vtable swap.
pub fn install_condition() {
    if c_api::condition_installed() != 0 {
        return;
    }
    if c_api::forward_on() == 0 {
        c_api::kinds_reason(CText::of(c"forward"));
    } else if c_api::condition_pin() == 0 {
        c_api::kinds_reason(CText::of(c"condition_pin"));
    } else if swap(original(), c_api::condition_hook()) {
        c_api::condition_set(1);
    } else {
        c_api::kinds_reason(CText::of(c"condition_slot"));
    }
}

/// Forget the forwarded event even if the slot cannot be restored.
pub fn restore_condition() {
    if c_api::condition_installed() != 0 && swap(c_api::condition_hook(), original()) {
        c_api::condition_set(0);
    }
    c_api::clear_object_event();
}

/// Arm both sites before the first tick or roll back both, preserving the last refusal.
pub fn arm() -> bool {
    if c_api::forward_on() == 0 {
        c_api::kinds_reason(CText::of(c"forward"));
    } else if !gate::active() || c_api::issued() != 0 {
        c_api::kinds_reason(CText::of(c"not_before_first_tick"));
    } else if !gate::on_frame_thread() {
        c_api::kinds_reason(CText::of(c"thread"));
    } else {
        install_now();
        install_condition();
        if c_api::now_installed() != 0 && c_api::condition_installed() != 0 {
            c_api::kinds_reason(CText::of(c"-"));
            return true;
        }
        restore_now();
        restore_condition();
    }
    false
}

/// Append the two flags and three counters in the mission owners' row.
pub fn status(out: *mut c_char, capacity: usize) -> i32 {
    let mut row = Row::begin_c(out, capacity);
    row.append_text(" kinds=").append_int(c_api::now_installed());
    row.append_text("/").append_int(c_api::condition_installed());
    row.append_text("/").append_i64(c_api::now_forwarded());
    row.append_text("/").append_i64(c_api::now_unscoped());
    row.append_text("/").append_i64(c_api::object_rewritten());
    row.end()
}
