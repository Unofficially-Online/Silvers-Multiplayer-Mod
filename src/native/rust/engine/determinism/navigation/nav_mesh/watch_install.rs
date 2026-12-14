//! Watch rebuild requests and component bounds using two entries on the live mesh stub page.
use core::ffi::CStr;

use x4::data::{component, nav_mesh_cache, walk_mesh};
use x4::hook::Code;
use x4::patch::{self, PAGE_EXECUTE_READ, PAGE_EXECUTE_READWRITE};
use x4::{Address, image};

use super::types::{BOUNDS_STUB, REQUEST_STUB, STUB_BYTES};
use super::{c_api as c, geometry_note};

x4::virtual_call_shim!(pub bounds_entry, query = geometry_note::bounds_note, slot = component::slot::BOUNDS);

/// Both sites use five bytes. The bounds shim skips the original call's sixth byte.
const REQUEST: u32 = walk_mesh::proposed::function::REQUEST_REBUILD.rva;
/// The gather's virtual call of component bounds.
pub(super) const BOUNDS: u32 = nav_mesh_cache::proposed::site::GATHER_CALL_BOUNDS.rva;
/// A jump on the page reads the adjacent absolute destination.
const JUMP: [u8; 6] = [0xff, 0x25, 0, 0, 0, 0];

/// Require a signed displacement with a strict 64 KiB margin at either end.
fn fits(distance: i64) -> bool {
    distance > i64::from(i32::MIN) + 0x10000 && distance < i64::from(i32::MAX) - 0x10000
}

/// Write one jump followed immediately by its absolute target.
fn stub(at: Address, target: Address) {
    at.store_plain(JUMP);
    at.offset(JUMP.len()).store_plain(target);
}

/// Other sites on this page are already live. Leave it executable throughout the update.
fn write(page: Address, request: Address, bounds: Address) -> bool {
    if patch::protect_code(page, STUB_BYTES, PAGE_EXECUTE_READWRITE).is_none() {
        return false;
    }
    stub(request, c::request_entry());
    stub(bounds, Code::of::<unsafe extern "C" fn()>(bounds_entry).address());
    if patch::protect_code(page, STUB_BYTES, PAGE_EXECUTE_READ).is_none() {
        return false;
    }
    patch::flush_code(page, STUB_BYTES);
    true
}

/// Restore only an owned five-byte prefix, attempting the second site even if the first failed.
pub fn uninstall() {
    if c::request_installed.get() != 0 && c::restore_request() != 0 {
        c::request_installed.set(0);
    }
    if c::bounds_installed.get() != 0 && c::restore_bounds() != 0 {
        c::bounds_installed.set(0);
    }
    if c::request_installed.get() == 0 && c::bounds_installed.get() == 0 {
        c::watch_on.set(0);
    }
}

/// Check the complete original instructions and the pinned request before changing the live page.
fn install() -> Result<(), &'static CStr> {
    if c::installed.get() == 0 || c::stubs.get().is_null() || c::issued() != 0 {
        return Err(c"watch_state");
    }
    if !c::reserve_rings() {
        return Err(c"watch_memory");
    }
    let start = image::address(REQUEST);
    if start.load_plain::<[u8; 7]>() != c::request_head()
        || c::request_pin() == 0
        || image::address(BOUNDS).load_plain::<[u8; 6]>() != c::bounds_call()
    {
        return Err(c"watch_pins");
    }
    let page = c::stubs.get();
    let request = page.offset(REQUEST_STUB);
    let bounds = page.offset(BOUNDS_STUB);
    if !fits(patch::rel32(start, request)) || !fits(patch::rel32(image::address(BOUNDS), bounds)) {
        return Err(c"watch_reach");
    }
    if !write(page, request, bounds) {
        return Err(c"watch_stubs");
    }
    c::set_resume(start.offset(c::request_head().len()));
    c::request_patch.set(patch::jump_bytes(patch::rel32(start, request)));
    c::bounds_patch.set(patch::call_bytes(patch::rel32(image::address(BOUNDS), bounds)));
    attach()
}

/// Install bounds first. The failed arm clears watch_on even if rollback retained an ownership bit.
fn attach() -> Result<(), &'static CStr> {
    c::watch_on.set(1);
    if c::attach_bounds() != 0 {
        c::bounds_installed.set(1);
    }
    if c::bounds_installed.get() != 0 && c::attach_request() != 0 {
        c::request_installed.set(1);
    }
    if c::request_installed.get() == 0 {
        uninstall();
        c::watch_on.set(0);
        return Err(c"watch_cas");
    }
    Ok(())
}

/// A diagnostic refusal changes the status stage without incrementing the stop counter.
pub fn arm() -> bool {
    if c::watch_on.get() != 0 {
        return true;
    }
    if let Err(why) = install() {
        c::set_stage(why.as_ptr());
        return false;
    }
    true
}

/// Compare the request before reading the bounds site.
pub fn owned() -> bool {
    c::watch_on.get() == 0
        || (image::address(REQUEST).read::<[u8; 5]>() == Some(c::request_patch.get())
            && image::address(BOUNDS).read::<[u8; 5]>() == Some(c::bounds_patch.get()))
}
