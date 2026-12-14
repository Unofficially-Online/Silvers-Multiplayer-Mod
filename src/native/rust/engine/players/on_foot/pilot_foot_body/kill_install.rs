//! The kill guard: KillRecursive's 6-byte virtual call of spare_on_kill (slot 641) rewritten to a 5-byte call
//! of a jump on pilot_slots' near page, which goes to the shim below; the shim asks `kill_resolve::spare_query`
//! with X4's registers kept and then makes X4's own call or answers "spared" (pfbody_kill_install).
use x4::data::component;
use x4::hook::Code;
use x4::{Address, image};

use super::c_api;
use super::kill_resolve;
use super::state::STATE;
use super::types::{CALL_BYTES, KILL_STUB_OFFSET};

x4::virtual_call_shim!(pub kill_entry, query = kill_resolve::spare_query, slot = component::slot::SPARE_ON_KILL);

/// The shim as code: what the stub on the near page jumps to (C's `(void *)pfbody_kill_entry`).
pub fn entry_code() -> Code {
    Code::of::<unsafe extern "C" fn()>(kill_entry)
}

/// The kill site in X4's image or a C test's stand-in (C's X4B(pnat_base, PFBODY_KILL_SITE)).
pub fn site() -> Address {
    image::address_in(c_api::image_base(), component::proposed::site::KILL_RECURSIVE_CALL_SPARE_ON_KILL.rva)
}

/// The site's call to our stub on the slots' near page; at take-1, before the first body is in a room
/// (pfbody_kill_install): whether the guard is in.
pub fn install() -> bool {
    if STATE.kill_installed.is_set() {
        return true;
    }
    let Some(page) = c_api::slot_page() else { return false };
    if site().load_plain::<[u8; 8]>() != STATE.kill_bytes.get() {
        return false;
    }
    let stub = page.address_at(KILL_STUB_OFFSET).expect("pfbody kill stub");
    let rel = stub.value() as i64 - (site().value() + CALL_BYTES) as i64;
    if rel <= i64::from(i32::MIN) || rel >= i64::from(i32::MAX) {
        return false;
    }
    // C's VirtualProtect is the gate's code_protect (read-write, the jump, execute-read, the flush).
    if !page.write(|code| code.jump(KILL_STUB_OFFSET, entry_code())) {
        return false;
    }
    let mut patched = [0u8; CALL_BYTES];
    patched[0] = 0xe8;
    patched[1..].copy_from_slice(&(rel as i32).to_le_bytes());
    STATE.kill_patched.set(patched);
    if c_api::kill_site_swap_in() == 0 {
        return false;
    }
    STATE.kill_installed.set(true);
    true
}
