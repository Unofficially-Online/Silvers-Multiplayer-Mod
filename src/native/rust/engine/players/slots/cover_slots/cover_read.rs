//! X4's cover things read as the C reads them: an object's vtable entry, a faction's ID text, whether a player
//! wears a cover and which, the universe player, this client's own slot, IsClass through the real-class entry.
use x4::facts::Slot;
use x4::{Address, CText, data, image};

use super::c_api;
use super::state::STATE;

/// The entry of `object`'s vtable at `slot` (plain loads of the vtable and the entry, as C's pcov_vtable).
pub fn entry(object: Address, slot: Slot) -> Address {
    object.load_plain::<Address>().offset(slot.offset()).load_plain::<Address>()
}

/// A faction's ID as X4's getters answer it: its std::string at +0x10, inline below 16 characters; "" for no
/// faction or an unreadable capacity (pcov_faction_id).
pub fn faction_id(faction: Address) -> CText {
    if faction.is_null() {
        return CText::of(c"");
    }
    let Some(capacity) = faction.offset(data::faction::proposed::ID_CAPACITY).read::<u64>() else {
        return CText::of(c"");
    };
    let text = faction.offset(data::faction::proposed::ID);
    if capacity < u64::from(data::string::proposed::INLINE_CAPACITY_10) {
        c_api::text_at(text)
    } else {
        c_api::text_at(text.load_plain::<Address>())
    }
}

/// Whether the player wears a cover: its own vfunc, Entity has_cover (slot 705) (pcov_has_cover).
pub fn has_cover(player: Address) -> bool {
    c_api::call_has_cover(entry(player, data::entity::slot::HAS_COVER_VSLOT), player) != 0
}

/// The player's cover faction: its own vfunc, Entity cover (slot 707).
pub fn cover_of(player: Address) -> Address {
    c_api::call_cover(entry(player, data::entity::slot::COVER_VSLOT), player)
}

/// Sets an object's cover faction (NULL: none) with X4's notify flag: Object set_cover (slot 722) (pcov_set_cover).
pub fn set_cover(object: Address, faction: Address) {
    c_api::call_set_cover(entry(object, data::object::slot::SET_COVER_VSLOT), object, faction, 1);
}

/// The component is of `class`: NULL no, else its real-class vfunc (slot 572) answers nonzero (pcov_is).
pub fn is_class(component: Address, class: u32) -> bool {
    !component.is_null()
        && c_api::call_is_class(entry(component, data::component::slot::IS_REAL_CLASS), component, class) != 0
}

/// The universe's player (the singleton: in a slot's scope the slot's player); NULL when unreadable
/// (pcov_singleton; guarded reads at the test-redirectable base).
pub fn singleton() -> Address {
    let instance = image::address_in(c_api::base(), data::universe::global::INSTANCE.rva);
    let universe = match instance.read::<Address>() {
        Some(universe) if !universe.is_null() => universe,
        _ => return Address::NULL,
    };
    universe.offset(data::universe::PLAYER.offset).read::<Address>().unwrap_or(Address::NULL)
}

/// This client's own slot: the tests', else pilot_stock's capture slot, else 1 (pcov_own_slot).
pub fn own_slot() -> u32 {
    let test = STATE.tests.own_slot.get();
    if test != 0 {
        return test;
    }
    let captured = c_api::capture_slot();
    if captured != 0 { captured } else { 1 }
}
