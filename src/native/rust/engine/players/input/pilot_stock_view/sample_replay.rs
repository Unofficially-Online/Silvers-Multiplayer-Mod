//! The capturing slot's view sampled, a slot's view replayed, and the replayed view for the camera routing (C:
//! pview_sample, pview_replay, pview_of, vpl_slot_count, vpl_soft_target, vpl_external_view).
use x4::Address;

use super::c_api;
use super::types::PILOT_SLOTS;
use super::view_answer::{View, of_slot, pack};

/// The camera's offset in the Universe.
const UNIVERSE_CAMERA: usize = 0x3d0;
/// The camera's mode in the camera (0: the cockpit).
const CAMERA_MODE: usize = 0x868;
/// The player's soft target (a runtime ID) in the player object.
const PLAYER_TARGET: usize = 0x6dd0;

/// What a frame's sample gives the capture.
pub struct Sample {
    /// Bit 0 cockpit, bit 1 floating.
    pub bits: u8,
    /// The soft target's portable ID; 1 a target without one, 0 none.
    pub target: u64,
}

/// The capturing slot's view of this frame (capturing client, frame thread); `fov` written once known (before its
/// finiteness check, as C); None: X4's functions not set, a failed read or a factor not finite.
pub fn sample(fov: &mut f32) -> Option<Sample> {
    let slot_player = c_api::slot_player();
    let player = if slot_player.is_null() { c_api::local_player() } else { slot_player };
    if !c_api::fns_set() {
        return None;
    }
    let mut universe = Address::NULL;
    if !c_api::read_local(c_api::universe_slot(), &mut universe) || universe.is_null() {
        return None;
    }
    let mut camera = Address::NULL;
    if !c_api::read_local(universe.offset(UNIVERSE_CAMERA), &mut camera) {
        return None;
    }
    let mut mode: i32 = 0;
    if !camera.is_null() && !c_api::read_local(camera.offset(CAMERA_MODE), &mut mode) {
        return None;
    }
    let cockpit = camera.is_null() || mode == 0;
    *fov = if !camera.is_null() && mode == 0 { c_api::camera_fov(camera) } else { 1.0 };
    if !fov.is_finite() {
        return None;
    }
    let bits = u8::from(cockpit) | if c_api::floating() { 2 } else { 0 };
    let mut runtime: u64 = 0;
    if !slot_player.is_null() && !c_api::target_family_replayed() {
        runtime = c_api::slot_target();
    } else if !player.is_null() {
        c_api::read_local(player.offset(PLAYER_TARGET), &mut runtime); // C ignores the answer: 0 stays 0
    }
    let mut target = 0;
    if runtime != 0 {
        target = c_api::portable(runtime);
        if target == 0 {
            target = 1;
            c_api::count_unportable();
        }
    }
    c_api::count_sample();
    Some(Sample { bits, target })
}

/// The replayed view of slot `slot` at tick `tick` (path_release, before the frame); an invalid record clears it.
pub fn replay(slot: u32, tick: u64, valid: bool, bits: u8, fov: f32, target: u64) {
    if !(1..=PILOT_SLOTS as u32).contains(&slot) {
        return;
    }
    let i = slot - 1;
    if valid {
        c_api::view_state_set(i, pack(tick, bits & 1 != 0, (bits >> 1) & 1 != 0, fov));
        c_api::target_replay_set(i, target);
    } else {
        c_api::view_state_set(i, 0);
        c_api::target_replay_set(i, 0);
    }
    c_api::target_tick_set(i, tick);
}

/// Slot `slot`'s replayed view and soft target this tick (0 when not replayed this tick), for other modules;
/// None for no slot or while not installed.
pub fn of(slot: u32) -> Option<(View, u64)> {
    if !(1..=PILOT_SLOTS as u32).contains(&slot) || !c_api::installed() {
        return None;
    }
    let view = of_slot(slot);
    let i = slot - 1;
    let target = if c_api::target_tick(i) == c_api::issued() { c_api::target_replay(i) } else { 0 };
    Some((view, target))
}

/// The slots the camera agent reads (native_gate_xs_camera): the pilot slots while stock piloting is armed and
/// the view installed, else 0.
pub fn slot_count() -> u32 {
    if c_api::stock_armed() && c_api::installed() { c_api::pilot_slot_count() } else { 0 }
}

/// Slot `k`'s soft target this tick (a portable ID; 1 a target without one, 0 none).
pub fn soft_target(k: u32) -> u64 {
    if k < 1 || k > slot_count() {
        return 0;
    }
    of(k).map_or(0, |(_, target)| target)
}

/// Slot `k`'s replayed view is external this tick.
pub fn external_view(k: u32) -> bool {
    k >= 1 && k <= slot_count() && of(k).is_some_and(|(view, _)| view.cockpit == 0)
}
