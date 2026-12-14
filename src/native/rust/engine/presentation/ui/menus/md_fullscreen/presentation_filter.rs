//! X4's calls through our stubs: the presentation of each listed cutscene (another slot's is not presented, the
//! owner's runs with the RNG word held), the presentation's end (jumped over for another slot's scene), and the
//! listener's camera (none for another slot's scene, so the listener stays on this client's camera).
use core::sync::atomic::Ordering::SeqCst;

use x4::Address;
use x4::data::{cutscene, cutscene_manager, std_list};
use x4::gate;

use super::c_api;
use super::cameras_apply::hide_cameras;
use super::scenes_find::{find, list_start, live, other};
use super::state::STATE;
use super::types::LIST_STEPS;

/// The manager's call of the presentation, for every cutscene of the list in every frame (C: mfs_enter).
pub fn enter(scene_cutscene: Address) {
    let scene = if live() { find(scene_cutscene) } else { None };
    if let Some(e) = scene.filter(|e| other(Some(e))) {
        STATE.passes.fetch_add(1, SeqCst);
        hide_cameras(e);
        let full = scene_cutscene.offset(cutscene::FULL_SCREEN).read::<u8>();
        if full.is_some_and(|f| f != 0)
            && scene_cutscene.offset(cutscene::PRESENTATION_ENTERED).read::<u8>() == Some(0)
        {
            scene_cutscene.offset(cutscene::PRESENTATION_ENTERED).store_plain::<u8>(1); // as X4's presentation leaves it
            if e.counted.get() == 0 {
                e.counted.set(1);
                STATE.hidden.fetch_add(1, SeqCst);
            }
        }
        return;
    }
    if let Some(e) = scene.filter(|e| e.owner.get() != 0) {
        // the owner's: X4's presentation, which runs on this client alone
        if e.counted.get() == 0
            && scene_cutscene.offset(cutscene::PRESENTATION_ENTERED).read::<u8>() == Some(0)
        {
            e.counted.set(1);
            STATE.shown.fetch_add(1, SeqCst);
        }
        let (rng, word) = c_api::rng_hold();
        c_api::enter(scene_cutscene);
        if !rng.is_null() && rng.load_plain::<u64>() != word {
            STATE.rng_moved.fetch_add(1, SeqCst);
            rng.store_plain::<u64>(word);
        }
        return;
    }
    c_api::enter(scene_cutscene);
}

/// The end's first instruction, through its stub: 1 jumps over the end of a presentation this client never made;
/// 0 runs it (the owner's with the RNG word held to the end's last); the entry goes (C: mfs_leave).
pub fn leave(scene_cutscene: Address) -> usize {
    let Some(e) = (if live() { find(scene_cutscene) } else { None }) else {
        return 0;
    };
    let other_slots = other(Some(e));
    let owned = e.owner.get() != 0;
    e.clear();
    if other_slots {
        STATE.skipped.fetch_add(1, SeqCst);
        return 1;
    }
    if owned && STATE.end_held.get() == 0 {
        let (rng, word) = c_api::rng_hold();
        STATE.end_rng.set(rng);
        STATE.end_word.set(word);
        STATE.end_held.set(1);
        STATE.held.fetch_add(1, SeqCst);
    }
    0
}

/// The end's last instruction, through its stub: the RNG word back (C: mfs_leave_done).
pub fn leave_done() {
    if STATE.end_held.get() == 0 {
        return;
    }
    STATE.end_held.set(0);
    let rng = STATE.end_rng.get();
    let word = STATE.end_word.get();
    if !rng.is_null() && rng.load_plain::<u64>() != word {
        STATE.rng_moved.fetch_add(1, SeqCst);
        rng.store_plain::<u64>(word);
    }
    STATE.end_rng.set(Address::NULL);
}

/// The listener's camera, through its stub: none for another slot's scene, so the listener stays on this
/// client's own camera. Reads only: any thread (C: mfs_listener).
pub fn listener(manager: Address) -> Address {
    let camera = c_api::select(manager);
    if camera.is_null() || STATE.armed.get() == 0 || !gate::active() {
        return camera;
    }
    let Some((sentinel, mut node)) = list_start(manager, cutscene_manager::CUTSCENES) else {
        return camera;
    };
    let mut steps = 0;
    // The cutscene X4's camera choice took.
    while !node.is_null() && node != sentinel && steps < LIST_STEPS {
        let Some(at) = node.offset(std_list::proposed::NODE_VALUE).read::<Address>() else {
            return camera;
        };
        if !at.is_null() && takes_camera(at) {
            if !other(find(at)) {
                return camera;
            }
            STATE.listener_local.fetch_add(1, SeqCst);
            return Address::NULL;
        }
        let Some(next) = node.read::<Address>() else {
            return camera;
        };
        node = next;
        steps += 1;
    }
    camera
}

/// The cutscene has a letterbox or a cinematic mode (both bytes read, in that order), as X4's camera choice asks.
fn takes_camera(at: Address) -> bool {
    let Some(letterbox) = at.offset(cutscene::LETTERBOX).read::<u8>() else {
        return false;
    };
    let Some(cinematic) = at.offset(cutscene::CINEMATIC).read::<u8>() else {
        return false;
    };
    letterbox != 0 || cinematic != 0
}
