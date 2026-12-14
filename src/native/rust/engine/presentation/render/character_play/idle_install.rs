//! The idle draw and the overlay entry are armed together and restored only while still ours.
use x4::Address;
use x4::image::address;
use x4::patch::{self, CodePage};

use super::c_api as c;
use super::x4_needs::{IDLE, IDLE_BLOCK, IDLE_BYTES, IDLE_CALL, OVERLAY, OVERLAY_SLOT, looks_match};

/// Size in bytes of the retained page holding the idle draw stub.
pub const PAGE: usize = 4096;
/// The call still targets the game's exponential draw.
const ORIGINAL: i32 = 0;
/// The call targets our retained stub.
const OURS: i32 = 1;
/// The instruction is unreadable or no longer matches either known target.
const FOREIGN: i32 = -1;

/// Relative displacement from the end of the idle call in the running image.
fn relative(to: Address) -> i32 {
    patch::rel32(address(IDLE_CALL.rva), to) as i32
}

/// Identify the unmodified call before comparing against our retained page.
pub fn state() -> i32 {
    let Some([0xe8, a, b, d, e]) = address(IDLE_CALL.rva).read::<[u8; 5]>() else {
        return FOREIGN;
    };
    let displacement = i32::from_le_bytes([a, b, d, e]);
    if displacement == relative(address(IDLE)) {
        return ORIGINAL;
    }
    let page = c::idle_page();
    if !page.is_null() && displacement == relative(page) { OURS } else { FOREIGN }
}

/// Hash a private copy with the original call restored, leaving the running body untouched.
pub fn pins() -> bool {
    let mut block = [0; IDLE_BYTES];
    if state() == FOREIGN || !address(IDLE_BLOCK).read_into(&mut block) {
        return false;
    }
    let start = (IDLE_CALL.rva - IDLE_BLOCK) as usize + 1;
    block[start..start + 4].copy_from_slice(&relative(address(IDLE)).to_le_bytes());
    looks_match(&block)
}

/// Reuse a previous allocation even if an earlier install failed while writing it.
fn page() -> Option<CodePage<PAGE>> {
    if let Some(saved) = c::page() {
        return Some(saved);
    }
    let chosen = CodePage::<PAGE>::near(IDLE_CALL, |candidate| {
        let d = patch::rel32(address(IDLE_CALL.rva), candidate.address_at(0).expect("page start"));
        d > i64::from(i32::MIN) + PAGE as i64 && d < i64::from(i32::MAX) - PAGE as i64
    });
    c::save_page(chosen);
    chosen
}

/// Compare just the four displacement bytes with the view patcher's original operation.
fn change_call(expected: Address, to: Address) -> bool {
    c::change_displacement(IDLE_CALL.rva + 1, relative(expected), relative(to))
}

/// Install the overlay first, taking it back if the idle call no longer points to the original.
pub fn install() -> bool {
    if c::apart.get() != 0 {
        return true;
    }
    let slot = address(OVERLAY_SLOT);
    if !pins() || state() != ORIGINAL || slot.load_plain::<Address>() != address(OVERLAY) {
        return false;
    }
    let Some(page) = page() else {
        return false;
    };
    if !page.write(|writer| writer.jump(0, c::idle_hook())) {
        return false;
    }
    c::idle_calls.set(0);
    c::overlay_drew.set(0);
    c::overlay_calls.set(0);
    if !patch::swap_entry(slot, address(OVERLAY), c::overlay_hook()) {
        return false;
    }
    if !change_call(address(IDLE), c::idle_page()) {
        patch::swap_entry(slot, c::overlay_hook(), address(OVERLAY));
        return false;
    }
    c::apart.set(1);
    true
}

/// The destination alone is insufficient. Verify the bytes of the jump as well.
pub fn owned() -> bool {
    c::apart.get() == 0
        || (state() == OURS
            && c::page().is_some_and(|p| p.holds_jump(0, c::idle_hook()))
            && address(OVERLAY_SLOT).load_plain::<Address>() == c::overlay_hook())
}

/// A foreign entry is left alone. Try both exchanges even if the first fails.
pub fn restore() -> bool {
    if c::apart.get() == 0 {
        return true;
    }
    let idle = state() != OURS || change_call(c::idle_page(), address(IDLE));
    let slot = address(OVERLAY_SLOT);
    let overlay = slot.load_plain::<Address>() != c::overlay_hook()
        || patch::swap_entry(slot, c::overlay_hook(), address(OVERLAY));
    if idle && overlay {
        c::apart.set(0);
    }
    idle && overlay
}
