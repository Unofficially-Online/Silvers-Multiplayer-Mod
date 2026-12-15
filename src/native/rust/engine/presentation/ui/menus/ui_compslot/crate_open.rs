//! A crate click uses the originating camera only during capture. All clients open it for the same player.
use x4::{Address, CText, image};

use super::c_api::{self, SLOTS};
use super::state::{STATE, bump};

pub use super::x4_needs::{CRATE, DATA, LOCKBOX, MONEY, OPEN, SLOT, WARES};

/// Empty or unreadable crates cannot pay out a second time.
fn contents(wares: u64, money: u64, [first, last]: [usize; 2]) -> bool {
    wares != 0 || money != 0 || first != last
}

/// Require a live crate with the same method as the original click.
fn method(object: Address) -> Option<Address> {
    let base = c_api::image_base();
    if object.is_null() || base.is_null() {
        return None;
    }
    let table = object.read::<Address>().filter(|p| !p.is_null())?;
    let open = table.offset(8 * SLOT).read::<Address>()?;
    (open >= base && image::rva900(open.value() - base.value()) == OPEN).then_some(open)
}

/// Validate all three possible kinds of contents before calling the engine.
fn available(object: Address) -> Option<bool> {
    Some(contents(object.offset(WARES).read()?, object.offset(MONEY).read()?, object.offset(DATA).read()?))
}

/// A missing player, action, or payload counts once as stale.
fn stale(reason: CText) -> CText {
    bump(&STATE.counts.stale);
    bump(&STATE.counts.crate_stale);
    reason
}

/// Only the canonical player or a walking guest in its own scope can receive this crate.
pub fn run(slot: u32, object: Address) -> CText {
    if !(1..=SLOTS).contains(&slot)
        || (slot >= 2 && (c_api::scope_slot() != slot || c_api::walking_fpc(slot).is_null()))
    {
        return stale(CText::of(c"scope"));
    }
    let Some(open) = method(object) else { return stale(CText::of(c"crate")) };
    if available(object) != Some(true) {
        return stale(CText::of(c"empty"));
    }
    let player = c_api::part_player(slot);
    if player.is_null() {
        return stale(CText::of(c"player"));
    }
    if c_api::open_crate(open, object, player) == 0 {
        bump(&STATE.counts.faults);
        bump(&STATE.counts.crate_stale);
        return CText::of(c"fault");
    }
    bump(&STATE.counts.applied);
    bump(&STATE.counts.crate_applied);
    CText::NULL
}

#[cfg(test)]
/// Tests for payload types and separate dispatch paths.
mod tests {
    use super::*;
    use crate::presentation::ui::menus::ui_compslot::classes_read::slot_performs;

    /// Wares, money and data each suffice once. An empty range never does.
    #[test]
    fn any_payload_can_pay_out() {
        assert!(contents(1, 0, [0, 0]));
        assert!(contents(0, 500, [0, 0]));
        assert!(contents(0, 0, [16, 24]));
        assert!(!contents(0, 0, [16, 16]));
        assert!(slot_performs(LOCKBOX));
        assert!(!slot_performs(CRATE));
    }
}
