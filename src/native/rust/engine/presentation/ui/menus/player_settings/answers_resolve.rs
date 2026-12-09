//! X4's three readers answered per owner faction (paint theme, clothing theme, ware illegal) and the getters'
//! faction ID argument: X4 calls these through the entry stubs, on any thread; the same world gives the same
//! answer everywhere.
use x4::c::Opaque;
use x4::{Address, data, os};

use super::c_api;
use super::state::{STATE, bump};
use super::types::{AT_CLOTHING, AT_PAINT, AT_WARES, KIND_APPLY};
use super::world_read::{canonical, is_player, live, load_pointer, slot_of, vector_holds, wares_hold};

/// An X4 pointer argument as an address.
fn address_of(pointer: Opaque) -> Address {
    Address::new(pointer.value())
}

/// An address as X4's pointer.
fn opaque_of(address: Address) -> Opaque {
    Opaque::of_value(address.value())
}

/// 0x6d83b0's whole body: the paint theme `object` gets for `faction` (pss_paint_for).
pub extern "C" fn paint_for(object: Opaque, faction: Opaque) -> Opaque {
    let (object, faction) = (address_of(object), address_of(faction));
    let counters = &STATE.counters;
    let k = slot_of(faction);
    if k != 0 {
        bump(&counters.reads_slot[0]);
        let theme = load_pointer(live(k, AT_PAINT));
        if !theme.is_null() {
            return opaque_of(theme);
        }
    } else if is_player(faction) {
        let own = canonical(AT_PAINT);
        if STATE.swap.slot.get() != 0 {
            bump(&counters.reads_player[0]);
        } else {
            bump(&counters.reads_stock[0]);
        }
        if let Some(own) = own {
            let theme = load_pointer(own);
            if !theme.is_null() {
                return opaque_of(theme);
            }
        }
    } else {
        bump(&counters.reads_stock[0]);
    }
    let properties = c_api::macro_properties(load_pointer(object.offset(data::component::MACRO)));
    opaque_of(load_pointer(properties.offset(data::macro_properties::proposed::DEFAULT_PAINT_THEME)))
}

/// 0x6bf530's choice: 0 X4's own path, 1 the NPC macro's default theme, else the theme (pss_clothing_for).
pub extern "C" fn clothing_for(_npc: Opaque, faction: Opaque) -> usize {
    let faction = address_of(faction);
    let counters = &STATE.counters;
    let k = if STATE.armed.get() != 0 { slot_of(faction) } else { 0 };
    if k != 0 {
        bump(&counters.reads_slot[1]);
        let theme = load_pointer(live(k, AT_CLOTHING));
        return if theme.is_null() { 1 } else { theme.value() };
    }
    if STATE.swap.slot.get() != 0 && is_player(faction) {
        let own = canonical(AT_CLOTHING);
        bump(&counters.reads_player[1]);
        let theme = own.map_or(Address::new(0), load_pointer);
        return if theme.is_null() { 1 } else { theme.value() };
    }
    bump(&counters.reads_stock[1]);
    0
}

/// 0x8fa710's whole body: `ware` is illegal to `faction`, unless a licence of `holder` makes it legal
/// (pss_illegal_to).
pub extern "C" fn illegal_to(ware: Opaque, faction: Opaque, holder: Opaque) -> u64 {
    let (ware, faction_at, holder_at) = (address_of(ware), address_of(faction), address_of(holder));
    let counters = &STATE.counters;
    let illegal = if faction_at.is_null() {
        let list = data::ware::proposed::ILLEGAL_FACTIONS
            + data::ware_faction_vector::proposed::ILLEGAL_FACTIONS_SIZE;
        !load_pointer(ware.offset(list)).is_null()
    } else {
        let k = slot_of(faction_at);
        if k != 0 {
            bump(&counters.reads_slot[2]);
            wares_hold(live(k, AT_WARES), ware)
        } else if is_player(faction_at) {
            let own = canonical(AT_WARES);
            if STATE.swap.slot.get() != 0 {
                bump(&counters.reads_player[2]);
            } else {
                bump(&counters.reads_stock[2]);
            }
            own.is_some_and(|own| wares_hold(own, ware))
        } else {
            bump(&counters.reads_stock[2]);
            vector_holds(
                ware.offset(data::ware::proposed::ILLEGAL_FACTIONS),
                u64::from(data::ware_faction_vector::proposed::ILLEGAL_FACTIONS_INLINE_CAPACITY),
                data::ware_faction_vector::proposed::ILLEGAL_FACTIONS_CAPACITY,
                data::ware_faction_vector::proposed::ILLEGAL_FACTIONS_SIZE,
                faction_at,
            )
        }
    };
    let flags = ware.offset(data::ware::proposed::FLAGS).load_plain::<u8>();
    if flags & 2 == 0 && !illegal {
        return 0;
    }
    let licence = ware.offset(data::ware::proposed::LICENCE_TYPE).load_plain::<u32>();
    if licence == 0 || holder_at.is_null() {
        return 1;
    }
    if c_api::has_licence(holder_at, licence, faction_at) != 0 { 0 } else { 1 }
}

/// The getters by faction ID: "player" in a menu of this client's slot (the view or the presentation open on the
/// UI thread) is this slot's faction (pss_faction_arg).
pub extern "C" fn faction_argument(id: Opaque) -> Opaque {
    let swap = &STATE.swap;
    if STATE.armed.get() == 0
        || id.is_null()
        || swap.slot.get() == 0
        || u32::from(swap.kind.at(0)) == KIND_APPLY
        || STATE.own_id.at(0) == 0
        || os::thread_id() != c_api::ui_thread()
    {
        return id;
    }
    let mut head = [0u8; 7];
    if !address_of(id).read_into(&mut head) || head != *b"player\0" {
        return id;
    }
    bump(&STATE.counters.rewrites);
    c_api::own_id_pointer()
}
