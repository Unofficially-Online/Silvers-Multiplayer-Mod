//! What the gate sees of pose local: the three arming entries (core's INSTALLS / tick check / finish rows) and the
//! Lua methods. It asks nothing of C.
use core::ffi::c_int;
use core::sync::atomic::Ordering::Relaxed;

use super::lua_export;
use super::site_switch::{install, restore};
use super::state::{K_DEFAULT, OFF, ON, STATE};

/// `flags` = mode (bits 0-1: 1 count, 2 on, 0 off) | k << 8 (0: K_DEFAULT): the mode set, our jump in for 1 and 2,
/// X4's bytes back for 0; true when it stands so.
pub fn arm(flags: u32) -> bool {
    let mode = flags & 3;
    if mode > ON {
        return false;
    }
    if mode == OFF {
        restore();
        return true;
    }
    let k = (flags >> 8) & 0xff;
    STATE.k.store(if k == 0 { K_DEFAULT } else { k }, Relaxed);
    STATE.mode.store(mode, Relaxed);
    if install() {
        return true;
    }
    STATE.mode.store(OFF, Relaxed);
    false
}

/// Nothing ever asks for a stop: the jump only skips drawing work.
fn stop_due() -> c_int {
    0
}

/// The stop reason the tick body names when the module asks for a stop (docs/LOCKSTEP-REGISTRY.txt 271).
pub const STOP_REASON: u32 = 271;

x4::c_api! {
    module "presentation/render/pose_local" prefix x4posel;
    functions {
        fn pose_local_install(flags: c_int) -> c_int = c_int::from(arm(flags as u32));
        fn pose_local_stop_due() -> c_int = stop_due();
        fn pose_local_restore() = restore();
    }
    lua {
        lua_pose_local = lua_export::pose_local;
        lua_pose_local_status = lua_export::pose_local_status;
    }
    constants {
        #[c_define] POSE_LOCAL_STOP_REASON = STOP_REASON;
    }
}
