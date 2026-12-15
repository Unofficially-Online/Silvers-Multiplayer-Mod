//! What the gate sees of cache prefetch: the three arming entries (core's INSTALLS / tick check / finish rows), the
//! original-byte view of its site (core's fp_patch_overlaps / fp_patch_view rows) and the Lua methods. It asks
//! nothing of C.
use core::ffi::{c_int, c_void};

use x4::c::{flag, slice_mut};

use super::lua_export;
use super::site_switch::{install, k_of, overlaps, restore, unpatch_copy};

/// `flags` = K (bits 0-7: the lookahead in children, 1..15; 0 off): our jump in with that K, X4's bytes back for 0;
/// true when it stands so.
pub fn arm(flags: u32) -> bool {
    let asked = flags & 0xff;
    if asked == 0 {
        restore();
        return super::state::STATE.installed.load(core::sync::atomic::Ordering::SeqCst) == 0;
    }
    match k_of(asked) {
        Some(k) => install(k),
        None => false,
    }
}

/// Nothing ever asks for a stop: the page only adds a hint.
fn stop_due() -> c_int {
    0
}

/// The stop reason the tick body names when the module asks for a stop (docs/LOCKSTEP-REGISTRY.txt 269).
pub const STOP_REASON: u32 = 269;

x4::c_api! {
    module "presentation/render/cache_prefetch" prefix x4cpf;
    functions {
        fn cache_prefetch_install(flags: c_int) -> c_int = c_int::from(arm(flags as u32));
        fn cache_prefetch_stop_due() -> c_int = stop_due();
        fn cache_prefetch_restore() = restore();
        fn cpf_overlaps(source: *const c_void, bytes: usize) -> c_int = flag(overlaps(source as usize, bytes));
        fn cpf_unpatch_copy(source: *const c_void, copy: *mut c_void, bytes: usize) = if overlaps(source as usize, bytes) {
            unpatch_copy(source as usize, slice_mut(copy.cast::<u8>(), bytes));
        };
    }
    lua {
        lua_cache_prefetch = lua_export::cache_prefetch;
        lua_cache_prefetch_status = lua_export::cache_prefetch_status;
    }
    constants {
        #[c_define] CACHE_PREFETCH_STOP_REASON = STOP_REASON;
    }
}
