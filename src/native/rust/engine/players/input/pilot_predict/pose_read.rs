//! X4's pose of a slot ship (sample.h's predict_sample): its pathing bank in the bank the navigation controllers
//! read now, and the agent's flight limits; guarded reads only (UI thread, slot 6).
use x4::data::{agent as agent_data, component, navigation_controller, pathing_state, positional};
use x4::{Address, image};

use super::c_api;
use super::pose_measure::from_bank;
use super::types::Pose;

/// The floats of one pathing bank read (three rotation rows and the place, then the velocity fields).
const BANK_FLOATS: usize = 24;

/// One sample of a slot ship.
pub struct Sample {
    /// The pose in its parent.
    pub pose: Pose,
    /// The parent (its address as a number).
    pub frame: u64,
    /// The agent's flight limits.
    pub limits: [f32; 8],
    /// The bank's own velocity fields +0x40..+0x5f as read (frame unknown).
    pub native: [f32; 8],
    /// The bank's xyz of its four rows as read.
    pub sim: [f32; 12],
}

/// predict_sample: slot `index`'s (0-based) ship pose, parent, limits and raw fields; None when the slot has no ship,
/// a read fails, the bank is not a pose or the limits are not valid (C's reads in C's order).
pub fn read(index: u32) -> Option<Sample> {
    if c_api::slot_resolved(index) == 0 {
        return None;
    }
    let (object, agent) = (c_api::slot_object(index), c_api::slot_agent(index));
    if object.is_null() || agent.is_null() {
        return None;
    }
    let parent = object.offset(component::PARENT.offset).read::<Address>()?;
    let controller =
        object.offset(positional::MOVEMENT_CONTROLLER).read::<Address>().filter(|c| !c.is_null())?;
    let banks =
        controller.offset(navigation_controller::STATE_SLOTS).read::<Address>().filter(|b| !b.is_null())?;
    let bank_index =
        image::read_global::<u32>(&navigation_controller::proposed::global::BANK_READ).filter(|&i| i <= 1)?;
    let mut bank = [0f32; BANK_FLOATS];
    if !banks.offset(bank_index as usize * pathing_state::BANK_SIZE as usize).read_slice(&mut bank) {
        return None;
    }
    let mut pose = Pose::ZERO;
    let mut rows = [0f32; 16];
    rows.copy_from_slice(&bank[..16]);
    if !from_bank(&rows, &mut pose) {
        return None;
    }
    let mut limits = [0f32; 8];
    if !agent.offset(agent_data::proposed::FLIGHT_LIMITS).read_slice(&mut limits)
        || !c_api::limits_valid(&limits)
    {
        return None;
    }
    let mut native = [0f32; 8];
    native.copy_from_slice(&bank[16..]);
    let mut sim = [0f32; 12];
    for i in 0..4 {
        sim[3 * i..3 * i + 3].copy_from_slice(&bank[4 * i..4 * i + 3]);
    }
    Some(Sample { pose, frame: parent.value() as u64, limits, native, sim })
}
