//! The canonical form's pins: the shield read, the three recharge-source getters it reproduces and the vtable
//! entries that lead to them, checked when gate.world_hash_shields arms it.
use x4::data::{shield_group, shield_recharge_source as source};
use x4::{Address, image, pin_ok};

/// The recharge source's vtable entry of `slot` holds the function at `function`'s address (a plain load, as C's).
fn entry_holds(slot: x4::facts::Slot, function: &x4::facts::Function) -> bool {
    let entry = image::address(source::global::VTABLE.rva).offset(slot.offset());
    entry.load_plain::<Address>() == function.entry()
}

/// Every function the canonical form reproduces matches its pin and the vtable still points at them.
pub fn canonical_pins() -> bool {
    pin_ok(&shield_group::proposed::pin::CURRENT_VALUE)
        && pin_ok(&shield_group::proposed::pin::CURRENT_VALUE_THUNK)
        && pin_ok(&source::proposed::pin::MAX_WHOLE)
        && pin_ok(&source::proposed::pin::DELAY_WHOLE)
        && pin_ok(&source::proposed::pin::RATE_WHOLE)
        && pin_ok(&shield_group::proposed::pin::DELAY)
        && pin_ok(&shield_group::proposed::pin::RATE)
        && entry_holds(source::proposed::slot::MAXIMUM, &source::proposed::pin::MAX_WHOLE)
        && entry_holds(source::proposed::slot::RECHARGE_DELAY, &source::proposed::pin::DELAY_WHOLE)
        && entry_holds(source::proposed::slot::RECHARGE_RATE, &source::proposed::pin::RATE_WHOLE)
}
