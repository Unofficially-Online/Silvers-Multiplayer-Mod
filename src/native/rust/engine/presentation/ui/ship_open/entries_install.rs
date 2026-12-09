//! The six ship vtable entries of slot 1147 (is open to pilot): made ours at arming, checked every tick, given
//! back at the stop, through script_rng's slot swap.
use x4::data::ship;
use x4::{Address, image};

use super::c_api;
use super::state::{STATE, VTABLES};

/// Vtable `i`'s entry of slot 1147.
fn entry(i: usize) -> Address {
    image::address(c_api::vtable_rva(i as u32)).offset(ship::slot::IS_OPEN_TO_PILOT.offset())
}

/// The entry's RVA as script_rng's slot swap takes it.
fn entry_rva(i: usize) -> u32 {
    c_api::vtable_rva(i as u32).wrapping_add(ship::slot::IS_OPEN_TO_PILOT.offset() as u32)
}

/// X4's own answer function.
fn original() -> Address {
    image::address(ship::proposed::function::IS_OPEN_TO_PILOT.rva)
}

/// True when every entry we swapped still points at the wrapper (sopen_owned).
pub fn install_owned() -> bool {
    (0..VTABLES)
        .all(|i| STATE.swapped.at(i) == 0 || entry(i).load_plain::<usize>() == c_api::wrapper().value())
}

/// X4's value back into every entry we swapped; false when one is no longer ours (sopen_unswap).
fn unswap() -> bool {
    let mut all = true;
    for i in 0..VTABLES {
        if STATE.swapped.at(i) != 0 {
            if c_api::slot_swap(entry_rva(i), c_api::wrapper(), original()) != 0 {
                STATE.swapped.set_at(i, 0);
            } else {
                all = false;
            }
        }
    }
    all
}

/// The six entries made ours, on every client before the session runs; false when an entry is not X4's
/// (sopen_install).
pub fn install() -> bool {
    if STATE.installed.get() != 0 {
        return true;
    }
    for i in 0..VTABLES {
        if entry(i).read::<usize>() != Some(original().value()) {
            unswap();
            return false;
        }
        if c_api::slot_swap(entry_rva(i), original(), c_api::wrapper()) == 0 {
            unswap();
            return false;
        }
        STATE.swapped.set_at(i, 1);
    }
    STATE.installed.set(1);
    true
}

/// At the stop: X4's entries back; a foreign value stays, the tick check names it (sopen_restore).
pub fn restore() {
    if STATE.installed.get() == 0 {
        return;
    }
    if unswap() {
        STATE.installed.set(0);
    }
}

/// True unless installed and an entry is no longer ours (sopen_intact).
pub fn install_intact() -> bool {
    STATE.installed.get() == 0 || install_owned()
}
