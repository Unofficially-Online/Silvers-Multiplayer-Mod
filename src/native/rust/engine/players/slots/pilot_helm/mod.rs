//! Pilot helm: the ship's NPC pilot gives a player 2..N the seat, and takes the ship back at the stand-up.
//! X4 does this for its own player only: in a slot's scope this module finds the NPC as X4's click does and posts
//! the same MD signals (leave the chair, return to it) outside every scope in the same pass.
//! Turn on: native_gate_pilot_helm = true (session default; needs native_gate_pilot_foot_slots; stop 225).
//! Limits: a critical order keeps the NPC and the slot stays on foot; the NPC's line is not spoken.
//! History: docs/native/history/pilot_helm.md
mod c_api;
mod helm_arm;
mod lua_export;
mod npcs_find;
mod pins_verify;
mod seats_resolve;
mod signals_write;
mod state;
mod status_write;
mod types;

use x4::CText;

use state::STATE;

/// Records a failure: stage "failed", the first reason kept, the stop flag up, X4's async failure noted; always
/// false, the caller's "not done" (stop reason 225) (phelm_fail).
pub fn fail(why: CText) -> bool {
    STATE.stage.set(CText::of(c"failed"));
    if STATE.why.get().bytes().expect("phelm_why") == b"-" {
        STATE.why.set(why);
    }
    c_api::set_failed(1);
    c_api::async_fail(why);
    false
}

/// Whether the module is armed and `slot` is a player slot 2..N it serves (every entry point's first check).
pub fn slot_served(slot: u32) -> bool {
    c_api::armed() != 0 && (2..=c_api::PLAYER_SLOTS as u32).contains(&slot)
}
