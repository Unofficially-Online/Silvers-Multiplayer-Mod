//! The restore at an abnormal stop: the entry back to X4's, this client's cameras back to its own player's, a slot
//! player X4 holds taken off with X4's own call.
use x4::guard::{self, Filter};
use x4::{Address, CText, Ordering, data, image, os};

use super::c_api::{self, PLAYER_SLOTS};
use super::entry_install::install;
use super::state::STATE;

/// The universe's two shown cameras (+0x3c8 and +0x3d0, as X4's camera code writes them).
fn shown_cameras(universe: Address) -> [Address; 2] {
    let first = universe.offset(data::universe::proposed::ACTIVE_CAMERA);
    [first, first.offset(size_of::<Address>())]
}

/// Slot `slot`'s player shows its own camera on this client: X4's setter gives the picture back to `own` and
/// both shown cameras are written back where they still are the slot's (ptele_restore's camera part).
fn camera_back(slot: u32, universe: Address, own: Address) {
    let player = c_api::slot_player(slot);
    let Some(camera) = player.offset(data::player::CAMERA).read::<Address>() else { return };
    if camera.is_null() || camera == c_api::body_no_camera() || own.is_null() || own == camera {
        return;
    }
    let mut now = [Address::NULL; 2];
    if !universe.offset(data::universe::proposed::ACTIVE_CAMERA).read_slice(&mut now)
        || (now[0] != camera && now[1] != camera)
    {
        return;
    }
    if now[0] == camera && c_api::set_camera_set() {
        // X4's setter: +0x3c8 and the UI's notice; a fault leaves the plain writes below to do it.
        let _ = guard::catch(Filter::AccessViolation, || c_api::call_set_camera(own));
    }
    for cell in shown_cameras(universe) {
        if cell.load_plain::<Address>() == camera {
            cell.store_plain(own); // the setter faulted or is not there; +0x3d0 as X4 writes it (0x71a744)
        }
    }
    STATE.counts.cameras_back.fetch_add(1, Ordering::SeqCst);
}

/// Slot `slot`'s player that X4 holds in its parent's child table is taken off with X4's own call in its scope,
/// its seat's pointer back for the release; else counted as kept (ptele_restore's tree part).
fn take_off(slot: u32) {
    if (c_api::body_mask() >> (slot - 1)) & 1 != 0 || c_api::slot_listed(c_api::slot_player(slot)) == 0 {
        return;
    }
    if c_api::body_calls_set() == 0 || c_api::slot_enter(slot) == 0 {
        STATE.counts.kept.fetch_add(1, Ordering::SeqCst);
        return;
    }
    let mut fault = 0;
    let _why = c_api::body_call(slot, &mut fault);
    let parent = c_api::body_parent(slot);
    if fault == 0 && parent.is_null() {
        let seat = c_api::slot_at(slot);
        c_api::slot_player(slot).offset(data::component::PARENT.offset).store_plain(seat);
        STATE.counts.taken_off.fetch_add(1, Ordering::SeqCst);
    } else {
        STATE.counts.kept.fetch_add(1, Ordering::SeqCst);
    }
    let _ = c_api::slot_leave(slot);
}

/// An abnormal stop (pilot_native's restore, after the bodies' restore, before the seats'): the frame thread
/// outside every scope only (ptele_restore).
pub fn restore() {
    if STATE.armed.get() == 0 {
        return;
    }
    if !install(false) {
        STATE.stage.set(CText::of(c"entry_left"));
    }
    let base = c_api::image_base();
    if os::thread_id() != c_api::ui_thread() || c_api::scope_slot() != 0 || base.is_null() {
        STATE.stage.set(CText::of(c"left"));
        return;
    }
    let universe = match image::address_in(base, data::universe::global::INSTANCE.rva).read::<Address>() {
        Some(universe) if !universe.is_null() => universe,
        _ => return,
    };
    let p1 = c_api::p1();
    let own = if p1.is_null() {
        Address::NULL
    } else {
        p1.offset(data::player::CAMERA).read::<Address>().unwrap_or(Address::NULL)
    };
    for slot in 2..=PLAYER_SLOTS as u32 {
        if c_api::slot_seated(slot) == 0 || c_api::slot_player(slot).is_null() {
            continue;
        }
        camera_back(slot, universe, own);
        take_off(slot);
    }
}
