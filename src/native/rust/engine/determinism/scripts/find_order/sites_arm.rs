//! The arm: both call sites aimed at their thunk slots (both or neither), once at boot before load; the per-tick
//! ownership check. The rel32 swap itself is the kept C part (c_kept_swap.h).
use x4::data::{find_component_action, find_space_in_range_action, scripts};
use x4::{Address, Ordering, gate, image, thunk};

use super::c_api;
use super::pins_verify::{verify_component, verify_space};
use super::state::STATE;
use super::types::{CALL_BYTES, CALL_OPCODE, SPACE_THUNK, THUNK, mode};

/// The component finds' call site (E8 to the store).
fn component_site() -> Address {
    image::address(find_component_action::site::STORE_CALL.rva)
}

/// The range finds' call site (E8 to the range store).
fn space_site() -> Address {
    image::address(find_space_in_range_action::site::STORE_CALL.rva)
}

/// The rel32 of the E8 at `site` to `target`, and the rel32 that sends it to thunk slot `slot` instead; None when
/// the bytes are not that call or the slot is out of rel32 reach. C's find_order_site_prepare.
fn prepare_site(site: Address, target: Address, slot: u32) -> Option<(i32, i32)> {
    let call = site.read::<[u8; CALL_BYTES]>()?;
    if call[0] != CALL_OPCODE {
        return None;
    }
    let rel = i32::from_le_bytes([call[1], call[2], call[3], call[4]]);
    let end = site.offset(CALL_BYTES).value();
    if end.wrapping_add_signed(rel as isize) != target.value() {
        return None;
    }
    // C's `thunk + slot`: with no page yet that is the slot's offset from NULL.
    let slot_address = thunk::Slot::at(slot).code().map_or(slot as usize, |code| code.address().value());
    let distance = (slot_address as isize).wrapping_sub(end as isize);
    let patched = i32::try_from(distance).ok()?;
    Some((rel, patched))
}

/// The component finds' two rel32s into the state; false when the site is not as expected. C's
/// find_order_prepare.
pub fn prepare_component() -> bool {
    let target = image::address(scripts::proposed::function::FIND_STORE_RESULT.rva);
    let Some((original, patched)) = prepare_site(component_site(), target, THUNK) else {
        return false;
    };
    STATE.install.original_rel.set(original);
    STATE.install.patched_rel.set(patched);
    true
}

/// The range finds' two rel32s into the state; false when the site is not as expected. C's
/// find_order_space_prepare.
pub fn prepare_space() -> bool {
    let target = image::address(find_space_in_range_action::function::STORE_RESULT.rva);
    let Some((original, patched)) = prepare_site(space_site(), target, SPACE_THUNK) else {
        return false;
    };
    STATE.install.space_original_rel.set(original);
    STATE.install.space_patched_rel.set(patched);
    true
}

/// Both installed calls still go to our slots (1 when nothing is installed). C's find_order_owned.
pub fn owned() -> bool {
    let install = &STATE.install;
    if install.space_installed.get() != 0
        && space_site().offset(1).load_plain::<i32>() != install.space_patched_rel.get()
    {
        return false;
    }
    if install.installed.get() == 0 {
        return true;
    }
    component_site().offset(1).load_plain::<i32>() == install.patched_rel.get()
}

/// The boot conditions of the arm: a session booting before load, on the UI thread, with the thunk page, the
/// identity map, the pins and both slots, and both sites as expected (C's order).
fn arm_ready() -> bool {
    if !gate::active()
        || gate::boot_mode() == 0
        || gate::boot_phase() != 0
        || gate::tick() != 0
        || !gate::on_frame_thread()
        || thunk::Slot::at(THUNK).code().is_none()
        || !c_api::world_identity_installed()
        || !verify_component()
        || !thunk::Slot::at(THUNK).ready()
        || !prepare_component()
    {
        return false;
    }
    verify_space() && thunk::Slot::at(SPACE_THUNK).ready() && prepare_space()
}

/// Arms `armed_mode` (observe or sort) once at boot, before load: both call sites through the thunks or neither;
/// idempotent on a loading-UI reload with the same mode. C's find_order_arm.
pub fn arm(armed_mode: i32) -> bool {
    let install = &STATE.install;
    if armed_mode != mode::OBSERVE && armed_mode != mode::SORT {
        return false;
    }
    if install.armed.get() != 0 {
        return gate::active() && install.installed.get() != 0 && install.mode.get() == armed_mode;
    }
    if !arm_ready() {
        return false;
    }
    if !c_api::swap(install.original_rel.get(), install.patched_rel.get()) {
        return false;
    }
    if !c_api::space_swap(install.space_original_rel.get(), install.space_patched_rel.get()) {
        let _ = c_api::swap(install.patched_rel.get(), install.original_rel.get());
        return false;
    }
    install.space_installed.set(1);
    install.mode.set(armed_mode);
    install.installed.set(1);
    install.armed.set(1);
    install.active.swap(1, Ordering::SeqCst);
    true
}
