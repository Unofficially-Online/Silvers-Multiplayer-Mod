//! The live pose: X4's own answer, then D, only for the presented controller in the scope (the copied vtable's
//! pose slot; X4 calls it on the frame and render threads).
use x4::{Address, Ordering};

use super::c_api;
use super::pose_compose::{apply, compose};
use super::state::STATE;
use super::types::Block;

/// X4's pose call for `this`: ours in the open scope for the presented controller, else X4's own unchanged
/// (peye_pose).
pub fn pose(this: Address, out: Address, time: f64, overwrite: u8) {
    if time.is_nan()
        || time < 0.0
        || this != STATE.ctl.get()
        || !STATE.live.is_set()
        || c_api::present_open() == 0
    {
        c_api::fpc_pose_call(this, out, time, overwrite);
        return;
    }
    let mut local = Block([0.0; 16]);
    let walker = STATE.walk_fpc.get();
    if !walker.is_null() {
        c_api::fpc_pose_call(walker, c_api::block_out(&mut local), time, 1); // slot k on foot: its own pose
    } else {
        c_api::fpc_pose_call(this, c_api::block_out(&mut local), time, 1);
        local.0 = apply(&local.0);
    }
    if overwrite != 0 {
        out.store_plain(local.0);
    } else {
        let mine = out.load_plain::<[f32; 16]>();
        out.store_plain(compose(&mine, &local.0));
    }
    STATE.poses.fetch_add(1, Ordering::SeqCst);
}
