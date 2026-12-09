//! The pilot chair of slots 2..N: X4's two trigger events of a sit-down (the chair config, then activate_chair),
//! posted to the seat's target in slot k's scope on every PC at the same tick; the session's first seat instant.
use core::ffi::CStr;

use x4::data::{
    animation, chair_config, character, class_id, component, connection_record, std_string, tags,
    trigger_animation_event,
};
use x4::guard::{self, Filter};
use x4::{Address, CText};

use super::c_api;
use super::seats_find::{is_of, seat_lookup};
use super::state::{STATE, bump, chair};
use super::types::{CHAIR_EVENTS, EVENT_ALIGNMENT, TextView, fold};
use super::{at, moves};

/// The chair's stop (its own reason through pilot_inputs' pchair_failed); always false (pchair_fail).
fn fail(why: &'static CStr) -> bool {
    STATE.chair_stage.set(CText::of(c"failed"));
    if STATE.chair_why.get().bytes().expect("pchair_why") == b"-" {
        STATE.chair_why.set(CText::of(why));
    }
    c_api::set_chair_failed(1);
    c_api::async_fail(CText::of(why));
    false
}

/// X4's chair config of a player's character: the character's own trigger by its config's name, else
/// chairconfig_default (pchair_config).
fn config_of(player_object: Address) -> i32 {
    let mut id = animation::proposed::TRIGGER_CHAIRCONFIG_DEFAULT as i32;
    let macro_object = player_object.offset(component::MACRO).load_plain::<Address>();
    let properties = c_api::character_properties(macro_object);
    let mut config = Address::NULL;
    if !properties.is_null() {
        config = properties.offset(character::proposed::CHAIR_CONFIG).load_plain::<Address>();
    }
    if !config.is_null() {
        let name = config.offset(chair_config::proposed::NAME);
        let length = name.offset(std_string::SIZE).load_plain::<u64>();
        let capacity = name.offset(std_string::CAPACITY).load_plain::<u64>();
        let mut text = name;
        if capacity >= std_string::proposed::INLINE_CAPACITY_10 as u64 {
            text = name.load_plain::<Address>();
        }
        let view = TextView { text, length };
        let got = c_api::trigger_id(length as usize, &view);
        if got != 0 {
            id = got;
        }
    }
    id
}

/// What the guarded part of a chair post found.
struct Found {
    /// A tagged record with a name and a target: the events went out.
    tagged: bool,
    /// The chair config posted first.
    config: i32,
    /// The target's runtime ID (0 unreadable).
    target: u64,
    /// 2: X4's allocator answered null (the posts stopped there).
    allocate_failed: bool,
}

/// The guarded part: the seat, X4's sit-down questions (target, connection, tagged record, target class, name),
/// then the two events (pfslot_chair's __try block).
fn post_events(player_object: Address, instant: u8, now: f64, found: &mut Found) {
    let mut out = [Address::NULL; 2];
    let record = seat_lookup(player_object, &mut out);
    let [target, connection] = out;
    let tag = at(tags::global::TAG_GET_UP.rva).load_plain::<i32>();
    if target.is_null()
        || connection.is_null()
        || record.is_null()
        || c_api::tag_has(record.offset(connection_record::proposed::TAGS), &tag) == 0
        || !is_of(target, class_id::proposed::POSITIONAL as i32, component::slot::IS_CLASS.offset())
    {
        return;
    }
    let name = record.offset(connection_record::proposed::NAME).load_plain::<Address>();
    if name.is_null() {
        return;
    }
    found.tagged = true;
    found.config = config_of(player_object);
    if let Some(id) = target.offset(component::RUNTIME_ID.offset).read::<u64>() {
        found.target = id;
    }
    for i in 0..CHAIR_EVENTS {
        let event = c_api::allocate(trigger_animation_event::proposed::SIZE as usize, EVENT_ALIGNMENT);
        if event.is_null() {
            found.allocate_failed = true;
            break;
        }
        let trigger = if i != 0 { animation::proposed::TRIGGER_ACTIVATE_CHAIR as i32 } else { found.config };
        c_api::event_construct(event, trigger, name, instant, instant);
        c_api::post_event(target, event, now, 0);
    }
}

/// In slot k's scope, at the replay of a sit-down or a seat: X4's chair events for P_k's control position; no
/// tagged record, name or target: nothing, as stock. False only on a failure (pfslot_chair).
pub fn post(k: u32, instant: u8) -> bool {
    if !STATE.chair_armed.is_set() {
        return true;
    }
    if c_api::chair_failed() != 0 {
        return false;
    }
    let player_object = if moves(k) { c_api::slot_player(k) } else { Address::NULL };
    if !moves(k) || player_object.is_null() || c_api::scope_slot() != k {
        return fail(c"chair_scope");
    }
    let mut now = 0.0;
    if c_api::time_now(&mut now) == 0 {
        return fail(c"chair_time");
    }
    let mut found = Found {
        tagged: false,
        config: animation::proposed::TRIGGER_CHAIRCONFIG_DEFAULT as i32,
        target: 0,
        allocate_failed: false,
    };
    let faulted =
        guard::catch(Filter::AccessViolation, || post_events(player_object, instant, now, &mut found))
            .is_err();
    if faulted || found.allocate_failed {
        return fail(if faulted { c"chair_fault" } else { c"chair_allocate" });
    }
    let seat = chair(k);
    if !found.tagged {
        bump(&seat.untagged);
        return true;
    }
    bump(&seat.posted);
    if instant != 0 {
        bump(&seat.instant);
    }
    seat.config.set(found.config);
    let words =
        [c_api::issued(), u64::from(k), found.target, u64::from(found.config as u32), u64::from(instant)];
    let mut digest = STATE.chair_digest.get();
    for word in words {
        for byte in word.to_le_bytes() {
            digest = fold(digest, byte);
        }
    }
    STATE.chair_digest.set(digest);
    true
}

/// pslot_seat_ship, in slot k's scope after the take: the slot's first seat of the session instant (the game's
/// start), every later one played; a joiner's rebuilt seat posts nothing (pfslot_chair_seat).
pub fn seat(k: u32) {
    if !STATE.chair_armed.is_set() || !moves(k) {
        return;
    }
    let seat = chair(k);
    let instant = u8::from(seat.seats.get() == 0);
    seat.seats.set(seat.seats.get().wrapping_add(1));
    if STATE.chair_hold.is_set() {
        bump(&seat.skipped);
        return;
    }
    post(k, instant);
}
