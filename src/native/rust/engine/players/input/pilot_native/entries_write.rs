//! Pointer compare-and-swap writes into X4 (vtable entries, the callback vector's entry) and the stock aim's
//! PlayerShootController vtable slot, installed at start-2 and removed at the stop (MoveWorker).
use x4::Address;
use x4::patch::{PAGE_READWRITE, protect_code, swap_entry_unprotected};

use super::c_api::*;

/// pnat_swap8(slot, expected, value, protect): one aligned pointer swapped in a compare-and-swap, the page made
/// writable around it when asked (C's VirtualProtect: the gate's code_protect); whether it held `expected`.
pub fn swap(slot: Address, expected: Address, value: Address, protect: bool) -> bool {
    if slot.value() & 7 != 0 {
        return false;
    }
    let mut old = 0u32;
    if protect {
        match protect_code(slot, 8, PAGE_READWRITE) {
            Some(was) => old = was,
            None => return false,
        }
    }
    let swapped = swap_entry_unprotected(slot, expected, value);
    if protect {
        let _ = protect_code(slot, 8, old);
    }
    swapped
}

/// pstk_aim_install: our aim in PlayerShootController's aim slot (once); then the aim switched on.
pub fn aim_install() -> bool {
    if aim_installed() != 0 {
        return true;
    }
    let original = aim_original();
    if original.is_null() || !swap(aim_slot(), original, own_aim(), true) {
        return false;
    }
    set_aim_installed(1);
    set_aim_on(1);
    true
}

/// pstk_aim_uninstall: the aim switched off, then X4's aim back in its slot when ours is there.
pub fn aim_uninstall() -> bool {
    set_aim_on(0);
    if aim_installed() == 0 {
        return true;
    }
    if !swap(aim_slot(), own_aim(), aim_original(), true) {
        return false;
    }
    set_aim_installed(0);
    true
}

/// pstk_aim_intact: ours is installed and still in the slot.
pub fn aim_intact() -> bool {
    aim_installed() != 0 && Address::new(aim_slot().load_plain::<usize>()) == own_aim()
}
