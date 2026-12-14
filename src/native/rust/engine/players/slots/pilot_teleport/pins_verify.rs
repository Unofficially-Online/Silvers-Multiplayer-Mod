//! The pins: X4's code the module calls, replaces or relies on, still as studied; the two vtable entries; the fade's
//! call after TeleportTo.
use x4::facts::Function;
use x4::{data, image};

use super::c_api;
use super::state::STATE;

/// The pinned functions in C's order (ptele_pin_table).
static FUNCTIONS: [&Function; 12] = [
    &data::player::proposed::pin::ON_TELEPORT_WHOLE,
    &data::teleport_event::proposed::pin::DISPATCH_WHOLE,
    &data::player::proposed::pin::TELEPORT_TO_WHOLE,
    &data::player::proposed::pin::TELEPORT_TARGET_WHOLE,
    &data::player::proposed::pin::UPDATE_TELEPORT_DECISION_BLOCK,
    &data::player::proposed::pin::UPDATE_TELEPORT_FADE_BLOCK,
    &data::shape::proposed::pin::CONTAINS_POINT_WHOLE,
    &data::entity::proposed::pin::TRANSPORT_TO_ROOM_AT_OFFSET_WHOLE,
    &data::universe::proposed::pin::SET_CAMERA_WHOLE,
    &data::player::proposed::pin::HANDLE_ACTION_WHOLE,
    &data::player::proposed::pin::MAY_TELEPORT_TO_WHOLE,
    &data::ui::proposed::pin::NOTICE_ACTION_WHOLE,
];

/// The vtable entries and what they must hold, in C's order: U::Player's slot 76 (on_teleport) and
/// U::TeleportEvent's slot 2 (its dispatch).
fn entries() -> [(u32, u32); 2] {
    [
        (
            data::player::proposed::site::VTABLE_TELEPORT_ENTRY.rva,
            data::player::proposed::function::ON_TELEPORT.rva,
        ),
        (
            data::teleport_event::proposed::global::VTABLE_DISPATCH_ENTRY.rva,
            data::teleport_event::function::DISPATCH.rva,
        ),
    ]
}

/// The entry at `entry` holds `target`'s address: relocated in the game, the file's preferred base plus its RVA in
/// a mapped copy (a plain 8-byte read, as C's memcpy).
fn entry_holds(entry: u32, target: u32) -> bool {
    let at = image::address(entry).load_plain::<u64>();
    at == image::address(target).value() as u64
        || at == data::image::proposed::PREFERRED_BASE + image::rva(target) as u64
}

/// Every pin matches; checked once and remembered, the first miss's RVA in pin_failed_rva (ptele_pins).
pub fn pins() -> bool {
    if STATE.pins_checked.get() == 0 {
        let mut ok = true;
        for function in FUNCTIONS {
            if !ok {
                break;
            }
            ok = x4::pin_ok(function);
            if !ok {
                c_api::set_pin_failed_rva(function.rva);
            }
        }
        for (entry, target) in entries() {
            if !ok {
                break;
            }
            ok = entry_holds(entry, target);
            if !ok {
                c_api::set_pin_failed_rva(entry);
            }
        }
        // The fade's call after TeleportTo returns to the player update (pilot_death's fade, its third site).
        if ok {
            let site = &data::player::proposed::site::UPDATE_TELEPORT_FADE_CALL;
            ok = image::call_target_before(data::player::proposed::UPDATE_FADE_RETURN) == Some(site.target);
            if !ok {
                c_api::set_pin_failed_rva(site.rva);
            }
        }
        STATE.pins_checked.set(if ok { 1 } else { -1 });
    }
    STATE.pins_checked.get() == 1
}
