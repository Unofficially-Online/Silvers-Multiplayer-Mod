//! The builder and lookup sites share one page of indirect jumps, including the unused sites.
use x4::patch::{self, PAGE_EXECUTE_READ, PAGE_READWRITE};
use x4::{Address, image};

use super::types::{SITES, STUB_BYTES};
use super::x4_needs::site;
use super::{c_api as c, sites_update};

/// Spacing of adjacent jump entries.
const STRIDE: usize = 32;
/// Jump through the address stored immediately after the instruction.
const JUMP: [u8; 6] = [0xff, 0x25, 0, 0, 0, 0];

/// Start of the jump reserved for this site.
pub fn stub(index: usize) -> Address {
    c::stubs.get().offset(STRIDE * index)
}

/// Both ends of the full page must be reachable from every instruction.
fn fits(base: usize) -> bool {
    (0..SITES).all(|i| {
        let after = sites_update::after(i).value();
        let low = base.wrapping_sub(after) as i64;
        let high = base.wrapping_add(STUB_BYTES).wrapping_sub(after) as i64;
        low >= i64::from(i32::MIN) && high <= i64::from(i32::MAX)
    })
}

/// Reuse the page across arms and restores, probing below the first pop before probing above it.
pub fn reserve() -> bool {
    if c::stubs.get().is_null() {
        let anchor = image::address(site(0).rva);
        let page = patch::alloc_near(anchor.as_c(), STUB_BYTES, |at| fits(at as usize));
        c::stubs.set(Address::new(page as usize));
    }
    !c::stubs.get().is_null()
}

/// Flush after the second protection change even if it failed.
pub fn write() -> bool {
    let base = c::stubs.get();
    if patch::protect_code(base, STUB_BYTES, PAGE_READWRITE).is_none() {
        return false;
    }
    for i in 0..SITES {
        let target = c::target(site(i).kind);
        let at = stub(i);
        at.store_plain(JUMP);
        at.offset(JUMP.len()).store_plain(target);
    }
    let ok = patch::protect_code(base, STUB_BYTES, PAGE_EXECUTE_READ).is_some();
    patch::flush_code(base, STUB_BYTES);
    ok
}

/// Check the guarded target first, then the same two individual opcode bytes as the original.
pub fn owned() -> bool {
    (0..SITES).all(|i| {
        let at = stub(i);
        at.offset(JUMP.len()).read::<Address>().is_some_and(|t| t == c::target(site(i).kind))
            && at.load_plain::<u8>() == JUMP[0]
            && at.offset(1).load_plain::<u8>() == JUMP[1]
    })
}
