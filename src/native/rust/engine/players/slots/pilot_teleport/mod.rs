//! Pilot teleport: X4's teleports of a player on foot, done for players 2..N without breaking the seat. U::Player's
//! teleport handler (slot 76) points at ours: a walking slot player is put in the room at X4's place in its own scope
//! (no stand-up, no ConnectTo); a suit's event is noted and boarded by the death module's pass; the undock key on
//! foot runs X4's TeleportTo; X4 taking a slot player stops the session (222).
//! Turn on: native_gate_pilot_teleport = true (default; needs pilot_foot_slots and pilot_foot_bodies).
//! History: docs/native/history/pilot_teleport.md
mod board_apply;
mod c_api;
mod entry_install;
mod event_resolve;
mod lua_export;
mod move_apply;
mod pins_verify;
mod rows_write;
mod session_arm;
mod session_restore;
mod state;
mod status_write;
mod takeover_verify;
mod types;
mod undock_apply;

use x4::CText;

use state::STATE;
use types::NO_REASON;

/// Records a failure: stage "failed", the first reason kept, the stop flag up, X4's async failure noted; always
/// false, the caller's "not done" (stop reason 222) (ptele_fail).
pub fn fail(why: CText) -> bool {
    STATE.stage.set(CText::of(c"failed"));
    if STATE.why.get().bytes().expect("ptele_why") == NO_REASON {
        STATE.why.set(why);
    }
    c_api::set_failed(1);
    c_api::async_fail(why);
    false
}

/// FNV-1a over five words' bytes, low byte first (the fold of ptele_apply and ptele_board).
pub fn fold_digest(words: &[u64; 5]) {
    for word in words {
        for byte in word.to_le_bytes() {
            STATE.digest.set(STATE.digest.get() ^ u64::from(byte));
            STATE.digest.set(STATE.digest.get().wrapping_mul(types::FNV_PRIME));
        }
    }
}
