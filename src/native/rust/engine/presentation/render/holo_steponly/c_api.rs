//! What the gate sees of holo_steponly: the three arming entries (core's INSTALLS / tick check / finish rows), the
//! status row and the Lua methods. It asks nothing of C.
use core::ffi::{c_char, c_int};

use x4::c::*;

use super::{entry_swap, lua_export, status_write};

/// The stop reason the tick body names when the module asks for a stop (docs/LOCKSTEP-REGISTRY.txt 270).
pub const STOP_REASON: u32 = 270;

x4::c_api! {
    module "presentation/render/holo_steponly" prefix x4hsk;
    functions {
        fn holo_steponly_install(flags: c_int) -> c_int = flag(entry_swap::install(flags as u32));
        fn holo_steponly_stop_due() -> c_int = flag(entry_swap::stop_due());
        fn holo_steponly_restore() = entry_swap::restore();
        fn holo_steponly_status(out: *mut c_char, capacity: usize) -> c_int = row(out, capacity, status_write::status);
    }
    lua {
        lua_holo_steponly = lua_export::holo_steponly;
        lua_holo_steponly_status = lua_export::holo_steponly_status;
    }
    constants {
        #[c_define] HOLO_STEPONLY_STOP_REASON = STOP_REASON;
    }
}
