//! The scope's entry: a walking slot's camera without slot 1's chain, a seated slot's without the head link.
use x4::data::{camera, camera_movement_controller as link};
use x4::{Address, Ordering, image};

use super::c_api;
use super::chain_read;
use super::state::STATE;
use super::types::Chain;

/// The 9.00 RVA of an unknown link's vtable for the status, 0 when NULL or below the image (C's
/// `other && image && other >= image ? X4R(other) : 0`).
fn image_rva_of(vtable: Address) -> u32 {
    let base = image::base() as usize;
    if !vtable.is_null() && base != 0 && vtable.value() >= base { image::rva900_of(vtable) as u32 } else { 0 }
}

/// In pres_enter, with the eye's pose in place: takes slot 1's chain off `camera` (or starts it after the head
/// link) when this slot walks or sits; `slot_walking` reads the slot's flag where C does (pwcam_enter).
pub fn enter(camera: Address, slot_walking: impl FnOnce() -> bool) {
    STATE.open.set(false);
    let walk = STATE.on.is_set() && slot_walking() && !c_api::eye_walk_fpc().is_null();
    let seat = !walk && STATE.seat_on.is_set() && c_api::eye_seat_mode() != 0;
    if camera.is_null() || c_api::eye_published() == 0 || !(walk || seat) {
        return;
    }
    let chain = camera.offset(camera::MOVEMENT_CONTROLLER);
    let head = Address::new(chain.load_plain::<usize>());
    if head.is_null() {
        return; // nothing to take off
    }
    let (shake, longer) = match chain_read::seated_chain(head) {
        Chain::Seated { shake, longer } => (shake, longer),
        Chain::Other(vtable) => {
            STATE.other.fetch_add(1, Ordering::SeqCst);
            STATE.other_vtable.set(image_rva_of(vtable));
            return;
        }
    };
    // A shake or a long chain on a seated chain: the whole chain off.
    let whole = shake || longer;
    let at = if seat && !whole { chain_read::head_at(head) } else { 0 };
    if at < 0 {
        return; // seated without a head link or a shake: no head movement to keep off the UI
    }
    let mut put = Address::new(0);
    if seat && !whole && at == 0 {
        // The head first: the chain from its next link.
        match head.offset(link::proposed::NEXT).read::<usize>() {
            Some(next) => put = Address::new(next),
            None => return,
        }
    }
    if chain.compare_exchange_u64(head.value() as u64, put.value() as u64) != head.value() as u64 {
        return;
    }
    STATE.camera.set(camera);
    STATE.saved.set(head);
    STATE.put.set(put);
    STATE.open.set(true);
    if put.is_null() {
        super::offset_hold::enter(camera);
    }
    let counter = if longer {
        &STATE.long
    } else if !seat {
        &STATE.scopes
    } else if shake {
        &STATE.seat_shake
    } else if at != 0 {
        &STATE.seat_whole
    } else {
        &STATE.seat_scopes
    };
    counter.fetch_add(1, Ordering::SeqCst);
}
