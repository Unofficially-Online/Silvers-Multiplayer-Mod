//! The pins: X4's functions the stand-up, the walk and the sit-down call and follow, GetUpEvent's handler as
//! studied and the walking update's call site; the pilot chair's functions and X4's trigger table entries. Each
//! table is checked once at its arming; the first miss's RVA goes to pin_failed_rva.
use x4::c::is;
use x4::data::{
    animation, character, component, control_position, event_source, first_person_controller, helper_module,
    memory, player, room, ship, tags, trigger_animation_event, universe,
};
use x4::facts::{Function, Global, Site};
use x4::{CText, image};

use super::c_api;
use super::state::STATE;

/// The length of a `call rel32` (an x86 instruction, not an X4 number).
const CALL_LENGTH: u32 = 5;
/// The id's place in a trigger table entry, after the name's 8-byte pointer (C's `+ 8`).
const TRIGGER_ID_AT: usize = 8;
/// C's copy buffer for the walking update: its pinned size.
const UPDATE_COPY_BYTES: usize = first_person_controller::proposed::function::UPDATE.size as usize;

/// One row of the foot slots' pin table, by how C checks it (pfslot_pins).
enum Pin {
    /// A function as X4 has it, seen through FPC base's view of its own patch (fpcb_pin_hash).
    Hashed(&'static Function),
    /// The walking update: a copy with region_camera's patches undone, hashed.
    Original(&'static Function),
    /// Bytes compared with the running build's (C's X4EXPECT).
    Bytes(&'static Site),
}

/// The foot slots' pins in C's order (pfslot_pin_table).
static PINS: [Pin; 17] = [
    Pin::Hashed(&player::proposed::function::MAY_STAND_UP),
    Pin::Hashed(&player::proposed::pin::MAKE_FPC),
    Pin::Original(&first_person_controller::proposed::function::UPDATE),
    Pin::Hashed(
        &first_person_controller::pin::POSE_AT_TIME_ON_CAMERA_BASE_OR_WALKING_WITH_BOB_AND_FLOOR_WHOLE,
    ),
    Pin::Hashed(&player::proposed::pin::PLACE_AT_CONNECTION),
    Pin::Hashed(&control_position::proposed::pin::CONNECTION_TYPE),
    Pin::Hashed(&ship::proposed::function::STAND_UP_CONNECTION),
    Pin::Hashed(&room::proposed::function::WALKABLE_STAND_UP_CONNECTION),
    Pin::Hashed(&player::proposed::function::PLACE_AT_TAGGED_CONNECTION),
    Pin::Hashed(&ship::proposed::function::CONNECTION_RECORD),
    Pin::Hashed(&room::proposed::function::WALKABLE_CONNECTION_RECORD),
    Pin::Hashed(&tags::proposed::pin::HAS),
    Pin::Hashed(&player::proposed::pin::STAND_UP_PLACEMENT),
    Pin::Hashed(&player::proposed::function::IS_SEATED),
    Pin::Hashed(&first_person_controller::proposed::pin::COPY_CAMERA_BASE),
    Pin::Hashed(&component::proposed::pin::SEAT_UI_ANCHOR),
    Pin::Bytes(&player::proposed::site::GET_UP_EVENT_HANDLER_BODY),
];

/// The pilot chair's pins in C's order (pchair_pin_table).
static CHAIR_PINS: [&Function; 9] = [
    &trigger_animation_event::proposed::function::CONSTRUCT,
    &player::proposed::pin::CHAIR_TRIGGER_POSTS,
    &player::proposed::pin::SEAT_CHAIR_LOOKUP,
    &character::proposed::function::PROPERTIES,
    &animation::proposed::pin::TRIGGER_ID,
    &event_source::function::POST_EVENT,
    &memory::function::ALLOCATE,
    &helper_module::proposed::pin::START_SEAT,
    &player::proposed::pin::TELEPORT_SEAT,
];

/// One entry of X4's trigger table the chair posts by: where it is, the text it names, its id (pchair_triggers).
struct Trigger {
    /// The table entry ({name, id}, 16 bytes).
    entry: Global,
    /// The name's text in the image.
    name: Global,
    /// The id the posts use.
    id: u32,
    /// The text.
    text: &'static core::ffi::CStr,
}

/// The three triggers in C's order.
static TRIGGERS: [Trigger; 3] = [
    Trigger {
        entry: animation::proposed::global::TRIGGER_TABLE_ACTIVATE_CHAIR,
        name: animation::proposed::global::TRIGGER_NAME_ACTIVATE_CHAIR,
        id: animation::proposed::TRIGGER_ACTIVATE_CHAIR,
        text: c"activate_chair",
    },
    Trigger {
        entry: animation::proposed::global::TRIGGER_TABLE_CHAIRCONFIG_DEFAULT,
        name: animation::proposed::global::TRIGGER_NAME_CHAIRCONFIG_DEFAULT,
        id: animation::proposed::TRIGGER_CHAIRCONFIG_DEFAULT,
        text: c"chairconfig_default",
    },
    Trigger {
        entry: animation::proposed::global::TRIGGER_TABLE_DEACTIVATE_CHAIR,
        name: animation::proposed::global::TRIGGER_NAME_DEACTIVATE_CHAIR,
        id: animation::proposed::TRIGGER_DEACTIVATE_CHAIR,
        text: c"deactivate_chair",
    },
];

/// Whether one row of the foot slots' table holds (pfslot_pins' three branches).
fn holds(pin: &Pin) -> bool {
    match pin {
        Pin::Bytes(site) => image::bytes_are(site.rva, image::expect_bytes(site.rva, site.original())),
        Pin::Original(function) => original_holds(function),
        Pin::Hashed(function) => {
            is(c_api::fpc_view_hash(function.rva, function.size, CText::of(function.sha())))
        }
    }
}

/// The walking update as X4 has it: a copy read, region_camera's patches undone in it, hashed.
fn original_holds(function: &'static Function) -> bool {
    let mut copy = [0u8; UPDATE_COPY_BYTES];
    let size = function.size as usize;
    size <= copy.len()
        && image::address(function.rva).read_into(&mut copy[..size])
        && is(c_api::region_camera_original(function.rva, &mut copy[..size]))
        && x4::mem::hash_ok(&copy[..size], function.sha())
}

/// The walking update's call site still calls it (`call rel32` to the update).
fn call_site_holds() -> bool {
    let site = universe::proposed::site::FRAME_UPDATE_FPC_CALL_9FE604.rva;
    image::call_target_before(site + CALL_LENGTH)
        == Some(first_person_controller::proposed::function::UPDATE.rva)
}

/// pfslot_pins: every row, then the call site; checked once (pins_checked: 1 held, -1 failed).
pub fn slot_pins() -> bool {
    if STATE.pins_checked.get() == 0 {
        let mut ok = true;
        for pin in &PINS {
            ok = holds(pin);
            if !ok {
                c_api::set_pin_failed_rva(match pin {
                    Pin::Hashed(function) | Pin::Original(function) => function.rva,
                    Pin::Bytes(site) => site.rva,
                });
                break;
            }
        }
        if ok && !call_site_holds() {
            ok = false;
            c_api::set_pin_failed_rva(universe::proposed::site::FRAME_UPDATE_FPC_CALL_9FE604.rva);
        }
        STATE.pins_checked.set(if ok { 1 } else { -1 });
    }
    STATE.pins_checked.get() == 1
}

/// Whether one trigger table entry names its text (relocated, or the file's preferred base in a mapped copy) and id.
fn trigger_holds(trigger: &Trigger) -> bool {
    let entry = image::address(trigger.entry.rva);
    let at = entry.load_plain::<u64>();
    let id = entry.offset(TRIGGER_ID_AT).load_plain::<i32>();
    (at == image::address(trigger.name.rva).value() as u64
        || at == x4::data::image::proposed::PREFERRED_BASE + image::rva(trigger.name.rva) as u64)
        && id == trigger.id as i32
        && image::text_is(trigger.name.rva, trigger.text)
}

/// pchair_pins: the chair's functions, then the trigger entries; checked once (chair_pins_checked).
pub fn chair_pins() -> bool {
    if STATE.chair_pins_checked.get() == 0 {
        let mut ok = true;
        for function in &CHAIR_PINS {
            ok = x4::pin_ok(function);
            if !ok {
                c_api::set_pin_failed_rva(function.rva);
                break;
            }
        }
        for trigger in &TRIGGERS {
            if !ok {
                break;
            }
            ok = trigger_holds(trigger);
            if !ok {
                c_api::set_pin_failed_rva(trigger.entry.rva);
            }
        }
        STATE.chair_pins_checked.set(if ok { 1 } else { -1 });
    }
    STATE.chair_pins_checked.get() == 1
}
