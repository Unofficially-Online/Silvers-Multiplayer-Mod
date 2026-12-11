//! Transforms as region camera asks them: the calling thread's game time (C's rc_thread_time) and an object's
//! transform relative to an ancestor at that time (C's rc_gtr): from the view points' pose copy on a pass thread
//! (pose_resolve.rs), else X4's GetTransformRelativeTo started from the identity (C's rc_gtr_x4).
use x4::Address;
use x4::data::thread_state;
use x4::tls;

use super::c_api::call_native_gtr;
use super::pose_resolve::answer;

/// A PosRot as X4 writes it: translation, then three rows, four floats each, 16-byte aligned (X4's aligned stores).
#[repr(C, align(16))]
#[derive(Clone, Copy, Default)]
pub struct PosRot {
    /// The sixteen floats.
    pub m: [f32; 16],
}

/// The identity PosRot: GetTransformRelativeTo composes each object's local transform into the matrix it is given,
/// up the +0x70 chain to the ancestor, so its callers start it as this (C's rc_identity).
pub const IDENTITY: [f32; 16] =
    [0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0];

/// The calling thread's game time (its X4 thread block's copy; 0 on a thread without one).
pub fn thread_time() -> f64 {
    tls::block_load::<f64>(thread_state::GAME_TIME).unwrap_or(0.0)
}

/// X4's answer for `object` in `ancestor` at `time`, started from the identity (C's rc_gtr_x4).
pub fn transform_x4(object: Address, time: f64, ancestor: Address) -> PosRot {
    let mut pose = PosRot { m: IDENTITY };
    call_native_gtr(object, &mut pose.m, time, ancestor);
    pose
}

/// `object`'s transform in `ancestor` at `time` (C's rc_gtr): the pose copy's answer, else X4's.
pub fn transform_in(object: Address, time: f64, ancestor: Address) -> PosRot {
    match answer(object, time, ancestor) {
        Some(m) => PosRot { m },
        None => transform_x4(object, time, ancestor),
    }
}
