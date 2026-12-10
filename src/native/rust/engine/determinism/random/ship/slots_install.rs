//! Our Moves into the ship vtables' Move entries and back (C's ship_install, ship_install_slots, ship_restore,
//! ship_ml_arm, ship_ml_restore, ship_ml_owned). Each entry is swapped by the kept C compare-and-swap.
use x4::data::{ship, ship_extra_large, ship_large, ship_medium, ship_small};
use x4::{Address, Ordering, gate, image, os};

use super::c_api;
use super::state::STATE;

/// The DLL of the old fixed-tick mod, whose own swap of these entries ours must not race.
const FIXED_TICK_DLL: [u16; 23] = wide(b"x4lan_fixedtick_64.dll\0");

/// An ASCII text as a UTF-16 one (the terminating 0 included in `text`).
const fn wide<const N: usize>(text: &[u8; N]) -> [u16; N] {
    let mut out = [0u16; N];
    let mut i = 0;
    while i < N {
        out[i] = text[i] as u16;
        i += 1;
    }
    out
}

/// The small ship's Move entry (C's SHIP_ENTRY).
const SMALL_ENTRY: u32 = ship_small::proposed::site::VTABLE_MOVE_SLOT.rva;
/// The extra-large ship's Move entry (C's SHIP_XL_ENTRY).
const EXTRA_LARGE_ENTRY: u32 = ship_extra_large::proposed::site::VTABLE_MOVE_SLOT.rva;
/// The medium and large ships' Move entries, in C's order (C's ship_ml_entries).
const ML_ENTRIES: [u32; 2] =
    [ship_medium::proposed::site::VTABLE_MOVE_SLOT.rva, ship_large::proposed::site::VTABLE_MOVE_SLOT.rva];

/// X4's Move as an address.
fn x4_move_address() -> Address {
    ship::function::MOVE.entry()
}

/// The entry at `entry` holds `value` (a plain load, as C's `*(void **)X4P(entry)`).
fn entry_holds(entry: u32, value: Address) -> bool {
    image::address(entry).load_plain::<Address>() == value
}

/// The small ship's entry from `expected` to `value` (C's ship_swap).
pub fn small_swap(expected: Address, value: Address) -> bool {
    c_api::swap_at(SMALL_ENTRY, expected, value)
}

/// Both small and extra-large entries from X4's Move to ship_move; undone when the second fails.
pub fn install_slots() -> bool {
    if STATE.owned_slots.get() != 0 || !small_swap(x4_move_address(), c_api::move_hook()) {
        return false;
    }
    STATE.owned_slots.set(1);
    STATE.installed.set(1);
    STATE.restored.set(0);
    if !c_api::swap_at(EXTRA_LARGE_ENTRY, x4_move_address(), c_api::move_hook()) {
        restore();
        return false;
    }
    STATE.owned_slots.set(STATE.owned_slots.get() | 2);
    true
}

/// At boot (boot option bits 10, 11), without the old fixed-tick DLL and with X4's Move pinned: true when
/// installed; `seed` keys fixture ships.
pub fn install(seed: i32) -> bool {
    if gate::boot_mode() == 0
        || os::module_loaded(&FIXED_TICK_DLL)
        || !c_api::move_pinned()
        || !install_slots()
    {
        return false;
    }
    STATE.seeded.set(seed);
    true
}

/// At the stop: the medium and large entries, then the small and extra-large ones, back to X4's Move.
pub fn restore() {
    ml_restore();
    if STATE.installed.get() == 0 {
        return;
    }
    if STATE.owned_slots.get() & 1 != 0 && small_swap(c_api::move_hook(), x4_move_address()) {
        STATE.owned_slots.set(STATE.owned_slots.get() & !1);
    }
    if STATE.owned_slots.get() & 2 != 0
        && c_api::swap_at(EXTRA_LARGE_ENTRY, c_api::move_hook(), x4_move_address())
    {
        STATE.owned_slots.set(STATE.owned_slots.get() & !2);
    }
    let restored = STATE.owned_slots.get() == 0;
    STATE.restored.set(i32::from(restored));
    STATE.installed.set(i32::from(!restored));
}

/// The medium and large entries back to X4's Move; ml_installed ends when none is ours.
pub fn ml_restore() {
    for (i, &entry) in ML_ENTRIES.iter().enumerate() {
        let bit = 1u32 << i;
        if STATE.ml_slots.get() & bit != 0 && c_api::swap_at(entry, c_api::ml_move_hook(), x4_move_address())
        {
            STATE.ml_slots.set(STATE.ml_slots.get() & !bit);
        }
    }
    if STATE.ml_slots.get() == 0 {
        STATE.ml_installed.set(0);
    }
}

/// Both medium and large entries still ours where we took them (the gate's site check).
pub fn ml_owned() -> bool {
    ML_ENTRIES.iter().enumerate().all(|(i, &entry)| {
        STATE.ml_slots.get() & (1u32 << i) == 0 || entry_holds(entry, c_api::ml_move_hook())
    })
}

/// gate.actor_rng_ml(): after gate.actor_rng_all(), before the first tick, on the UI thread; true when armed.
/// Each entry must hold X4's Move.
pub fn ml_arm() -> bool {
    if STATE.ml_installed.get() != 0 {
        return gate::active() && c_api::actor_all_on();
    }
    if !gate::active()
        || gate::boot_mode() == 0
        || gate::boot_phase() != 0
        || gate::tick() != 0
        || !gate::on_frame_thread()
        || !c_api::actor_all_on()
        || STATE.installed.get() == 0
    {
        return false;
    }
    if !ML_ENTRIES.iter().all(|&entry| entry_holds(entry, x4_move_address())) {
        return false;
    }
    for counter in [&STATE.ml_calls, &STATE.ml_keyed, &STATE.ml_fixture, &STATE.ml_native] {
        counter.store(0, Ordering::SeqCst);
    }
    for (i, &entry) in ML_ENTRIES.iter().enumerate() {
        if !c_api::swap_at(entry, x4_move_address(), c_api::ml_move_hook()) {
            ml_restore();
            return false;
        }
        STATE.ml_slots.set(STATE.ml_slots.get() | 1u32 << i);
    }
    STATE.ml_installed.set(1);
    true
}
