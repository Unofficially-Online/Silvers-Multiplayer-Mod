//! Our listener into slot 8 of the ship vtables and back (C's death_swap, death_install_slots, death_install,
//! death_restore, death_all_arm, death_all_owned): the small and extra-large entries at boot, the medium and
//! large ones with 'all'. Each entry is swapped by the kept C compare-and-swap.
use x4::data::{ship, ship_extra_large, ship_large, ship_medium};
use x4::{Address, Ordering, gate, image, os};

use super::listener_run::all_on;
use super::state::STATE;
use super::{c_api, pose_record};

/// The DLL of the old fixed-tick mod, which patches the same code.
const FIXED_TICK_DLL: [u16; 23] = wide(b"x4lan_fixedtick_64.dll\0");
/// The DLL of the old combat mod, which patches the same code.
const COMBAT_DLL: [u16; 16] = wide(b"x4mp_combat.dll\0");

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

/// The small ship's kill listener entry (C's DEATH_ENTRY).
const SMALL_ENTRY: u32 = ship::proposed::site::VTABLE_KILL_LISTENER_SLOT.rva;
/// The extra-large ship's kill listener entry (C's DEATH_XL_ENTRY).
const EXTRA_LARGE_ENTRY: u32 = ship_extra_large::proposed::site::XL_VTABLE_KILL_LISTENER_SLOT.rva;
/// The medium ship's kill listener entry (C's DEATH_M_ENTRY).
const MEDIUM_ENTRY: u32 =
    ship_medium::global::VTABLE.rva + ship::slot::VTABLE_KILL_LISTENER_OFFSET.offset() as u32;
/// The large ship's kill listener entry (C's DEATH_L_ENTRY).
const LARGE_ENTRY: u32 =
    ship_large::global::VTABLE.rva + ship::slot::VTABLE_KILL_LISTENER_OFFSET.offset() as u32;
/// Every entry with its bit in owned_slots, in C's order: small, extra-large, medium, large.
const ENTRIES: [(u32, u32); 4] =
    [(1, SMALL_ENTRY), (2, EXTRA_LARGE_ENTRY), (4, MEDIUM_ENTRY), (8, LARGE_ENTRY)];

/// X4's kill listener as an address.
fn x4_listener_address() -> Address {
    ship::proposed::function::ON_KILL_EVENT.entry()
}

/// The entry at `entry` holds `value` (a plain load, as C's `*(void **)X4P(entry)`).
fn entry_holds(entry: u32, value: Address) -> bool {
    image::address(entry).load_plain::<Address>() == value
}

/// The small ship's entry from `expected` to `value` (C's death_swap).
pub fn small_swap(expected: Address, value: Address) -> bool {
    c_api::swap_at(SMALL_ENTRY, expected, value)
}

/// The small and extra-large entries from X4's listener to ours; undone when the second fails.
pub fn install_slots() -> bool {
    if STATE.owned_slots.get() != 0 || !small_swap(x4_listener_address(), c_api::listener_hook()) {
        return false;
    }
    STATE.owned_slots.set(1);
    STATE.installed.set(1);
    STATE.restored.set(0);
    if !c_api::swap_at(EXTRA_LARGE_ENTRY, x4_listener_address(), c_api::listener_hook()) {
        restore();
        return false;
    }
    STATE.owned_slots.set(STATE.owned_slots.get() | 2);
    true
}

/// At boot (native_gate_death_rng), without the old fixed-tick or combat DLL and with X4's listener pinned:
/// true when installed; `seed` keys the fixture's actors.
pub fn install(seed: i32) -> bool {
    if gate::boot_mode() == 0
        || os::module_loaded(&FIXED_TICK_DLL)
        || os::module_loaded(&COMBAT_DLL)
        || !c_api::listener_pinned()
        || !install_slots()
    {
        return false;
    }
    STATE.seeded.set(seed);
    true
}

/// At the stop: the wreck clock's entry, then every entry we hold, back to X4's; 'all' ends.
pub fn restore() {
    pose_record::restore();
    if STATE.installed.get() == 0 {
        return;
    }
    for (bit, entry) in ENTRIES {
        if STATE.owned_slots.get() & bit != 0
            && c_api::swap_at(entry, c_api::listener_hook(), x4_listener_address())
        {
            STATE.owned_slots.set(STATE.owned_slots.get() & !bit);
        }
    }
    STATE.all.store(0, Ordering::SeqCst);
    let restored = STATE.owned_slots.get() == 0;
    STATE.restored.set(i32::from(restored));
    STATE.installed.set(i32::from(!restored));
}

/// gate.death_all(): after the boot install, on the UI thread before the first step, the medium and large
/// entries join; true when 'all' is on.
pub fn all_arm() -> bool {
    if all_on() {
        return true;
    }
    if STATE.installed.get() == 0
        || STATE.restored.get() != 0
        || STATE.owned_slots.get() & 3 != 3
        || gate::tick() != 0
        || !gate::on_frame_thread()
    {
        return false;
    }
    for (bit, entry) in [(4, MEDIUM_ENTRY), (8, LARGE_ENTRY)] {
        if STATE.owned_slots.get() & bit == 0 {
            if !c_api::swap_at(entry, x4_listener_address(), c_api::listener_hook()) {
                return false;
            }
            STATE.owned_slots.set(STATE.owned_slots.get() | bit);
        }
    }
    STATE.all.store(1, Ordering::SeqCst);
    true
}

/// The four entries still ours (the gate's check every tick with 'all'; true without it).
pub fn all_owned() -> bool {
    if !all_on() {
        return true;
    }
    ENTRIES.iter().all(|&(_, entry)| entry_holds(entry, c_api::listener_hook()))
}
