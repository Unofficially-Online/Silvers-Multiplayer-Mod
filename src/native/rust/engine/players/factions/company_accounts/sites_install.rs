//! The stub page within reach of the sites, then the six sites (destinations first), and X4's bytes back at every
//! site that still holds ours. On the frame thread before the first tick, so no simulation code runs inside the
//! regions; the surplus hand-over's owner call crosses a 16-byte block and is written whole, the others by one
//! compare-and-swap of their block each.
use x4::data::container;
use x4::patch::{self, CodePage};
use x4::{Address, CText, image};

use super::c_api;
use super::sites_verify::pins;
use super::state::STATE;
use super::types::*;

/// One site's bytes swapped by a 16-byte compare-and-swap of its block (C's pview_cas over pnat_base).
fn swap_site(rva: u32, expected: &[u8], value: &[u8]) -> bool {
    patch::swap_block(c_api::pnat_base(), rva, expected, value)
}

/// A site across a 16-byte block, written whole when it holds `expected` (cacc_write: compare, protect, copy,
/// protection back, flush); only before the first tick or at the end, when nothing runs there.
fn write_site(rva: u32, expected: &[u8], value: &[u8]) -> bool {
    image::bytes_are_in(c_api::pnat_base(), rva, expected)
        && patch::write_code(image::address_in(c_api::pnat_base(), rva), value)
}

/// The site at `rva` holds `bytes` (C's plain memcmp of X4's code).
fn site_holds(rva: u32, bytes: &[u8]) -> bool {
    image::bytes_are_in(c_api::pnat_base(), rva, bytes)
}

/// A call from the site at `rva` to `target`, padded with `nop` to the site's length (cacc_call_bytes).
fn call_bytes<const N: usize>(rva: u32, target: Address) -> [u8; N] {
    let call = patch::call_bytes(patch::rel32(image::address_in(c_api::pnat_base(), rva), target));
    let mut out = [NOP; N];
    out[..call.len()].copy_from_slice(&call);
    out
}

/// A destination stub: `mov reg, imm64` (the cell's address), `mov reg, [reg]`, `ret`.
fn load_stub(mov: [u8; 2], cell: Address, load: [u8; 3]) -> [u8; LOAD_STUB_BYTES] {
    let mut stub = [0u8; LOAD_STUB_BYTES];
    stub[..2].copy_from_slice(&mov);
    stub[2..10].copy_from_slice(&(cell.value() as u64).to_le_bytes());
    stub[10..13].copy_from_slice(&load);
    stub[13] = RET;
    stub
}

/// The page accepted only when it lies well inside a rel32 of the owner update and of the account hand-over (the
/// surplus hand-over lies beside the latter).
fn page_in_reach(page: CodePage<PAGE_BYTES>) -> bool {
    let start = page.address_at(0).expect("page start").value() as i64;
    let base = c_api::pnat_base();
    let d = start.wrapping_sub(image::address_in(base, A_REGION).value() as i64);
    let e = start.wrapping_sub(image::address_in(base, B_REGION).value() as i64);
    let inside = |x: i64| x > i64::from(i32::MIN) + REACH_MARGIN && x < i64::from(i32::MAX) - REACH_MARGIN;
    inside(d) && inside(e)
}

/// The owner update's region start (CACC_A).
const A_REGION: u32 = container::proposed::pin::OWNER_UPDATE_PLAYER_OWNER_TEST.rva;
/// The account hand-over's region start (CACC_B).
const B_REGION: u32 = container::proposed::pin::ACCOUNT_HANDOVER_PLAYER_OWNER_TEST.rva;
/// The owner update's owner call (CACC_A_OWNER).
const A_OWNER: u32 = container::proposed::site::OWNER_UPDATE_OWNER_CALL.rva;
/// The owner update's destination load (CACC_A_DEST).
const A_DEST: u32 = container::site::OWNER_UPDATE_DESTINATION.rva;
/// The account hand-over's owner call (CACC_B_OWNER).
const B_OWNER: u32 = container::proposed::site::ACCOUNT_HANDOVER_OWNER_CALL.rva;
/// The account hand-over's destination move (CACC_B_DEST).
const B_DEST: u32 = container::proposed::site::ACCOUNT_HANDOVER_DESTINATION.rva;
/// The surplus hand-over's owner call (CACC_C_OWNER).
const C_OWNER: u32 = container::proposed::site::SURPLUS_HANDOVER_OWNER_CALL.rva;
/// The surplus hand-over's destination load (CACC_C_DEST).
const C_DEST: u32 = container::site::SURPLUS_HANDOVER_DESTINATION.rva;

/// X4's bytes of the six sites, as C names them (the destinations in the running build's form).
struct Originals {
    /// An owner call through rax (A and B).
    owner_call: [u8; OWNER_CALL_BYTES],
    /// The surplus hand-over's owner call through rdx.
    c_owner_call: [u8; OWNER_CALL_BYTES],
    /// The owner update's destination load.
    a_dest: [u8; A_DEST_BYTES],
    /// The account hand-over's destination move.
    b_dest: [u8; B_DEST_BYTES],
    /// The surplus hand-over's destination load.
    c_dest: [u8; C_DEST_BYTES],
}

/// The six sites' original bytes from C's tables (c_shared.h).
fn originals() -> Originals {
    let mut x4 = Originals {
        owner_call: [0; OWNER_CALL_BYTES],
        c_owner_call: [0; OWNER_CALL_BYTES],
        a_dest: [0; A_DEST_BYTES],
        b_dest: [0; B_DEST_BYTES],
        c_dest: [0; C_DEST_BYTES],
    };
    c_api::owner_call_bytes(&mut x4.owner_call);
    c_api::c_owner_call_bytes(&mut x4.c_owner_call);
    c_api::a_dest_bytes(&mut x4.a_dest);
    c_api::b_dest_bytes(&mut x4.b_dest);
    c_api::c_dest_bytes(&mut x4.c_dest);
    x4
}

/// X4's bytes back at every site that still holds ours, C's order; why = restore_refused when one was refused
/// (cacc_uninstall).
pub fn uninstall() {
    if !STATE.installed.is_set() {
        return;
    }
    let x4 = originals();
    let mut ok = true;
    let c_owner = STATE.c_owner_patched.get();
    if site_holds(C_OWNER, &c_owner) && !write_site(C_OWNER, &c_owner, &x4.c_owner_call) {
        ok = false;
    }
    let c_dest = STATE.c_dest_patched.get();
    if site_holds(C_DEST, &c_dest) && !swap_site(C_DEST, &c_dest, &x4.c_dest) {
        ok = false;
    }
    let a_owner = STATE.a_owner_patched.get();
    if site_holds(A_OWNER, &a_owner) && !swap_site(A_OWNER, &a_owner, &x4.owner_call) {
        ok = false;
    }
    let b_owner = STATE.b_owner_patched.get();
    if site_holds(B_OWNER, &b_owner) && !swap_site(B_OWNER, &b_owner, &x4.owner_call) {
        ok = false;
    }
    let a_dest = STATE.a_dest_patched.get();
    if site_holds(A_DEST, &a_dest) && !swap_site(A_DEST, &a_dest, &x4.a_dest) {
        ok = false;
    }
    let b_dest = STATE.b_dest_patched.get();
    if site_holds(B_DEST, &b_dest) && !swap_site(B_DEST, &b_dest, &x4.b_dest) {
        ok = false;
    }
    if ok {
        STATE.installed.set(false);
    } else {
        STATE.why.set(CText::of(c"restore_refused"));
    }
}

/// Our page near the regions, found once and kept (C's search from the owner update's 64 KiB boundary).
fn page() -> Option<CodePage<PAGE_BYTES>> {
    if let Some(page) = STATE.page.get() {
        return Some(page);
    }
    let page = CodePage::<PAGE_BYTES>::near_in(c_api::pnat_base(), A_REGION, SEARCH_SPAN, page_in_reach)?;
    STATE.page.set(Some(page));
    Some(page)
}

/// The stubs: the two owner jumps and the three destination loads of the cell (C's order of writes).
fn write_stubs(page: CodePage<PAGE_BYTES>) -> bool {
    let cell = c_api::dest_cell();
    page.write(|code| {
        code.fill_int3(0, FILLED_BYTES)
            && code.jump(STUB_OWNER, c_api::owner_code())
            && code.jump(STUB_OWNER_REAL, c_api::owner_real_code())
            && code.copy(STUB_DEST_RCX, &load_stub(MOV_RCX_IMM64, cell, LOAD_RCX))
            && code.copy(STUB_DEST_RDX, &load_stub(MOV_RDX_IMM64, cell, LOAD_RDX))
            && code.copy(STUB_DEST_RBX, &JNE_PAST_LOAD)
            && code
                .copy(STUB_DEST_RBX + JNE_PAST_LOAD.len() as u32, &load_stub(MOV_RBX_IMM64, cell, LOAD_RBX))
    })
}

/// The stub page, then the six sites; on a refused site the ones written go back (cacc_install).
pub fn install() -> bool {
    if STATE.installed.is_set() {
        return true;
    }
    if x4::os::thread_id() != c_api::ui_thread() {
        STATE.why.set(CText::of(c"thread"));
        return false;
    }
    if !pins() {
        STATE.why.set(CText::of(c"pins"));
        return false;
    }
    let Some(page) = page() else {
        STATE.why.set(CText::of(c"page"));
        return false;
    };
    if !write_stubs(page) {
        STATE.why.set(CText::of(c"page_protect"));
        return false;
    }
    let at = |offset: u32| page.address_at(offset).expect("stub");
    STATE.a_owner_patched.set(call_bytes(A_OWNER, at(STUB_OWNER)));
    STATE.b_owner_patched.set(call_bytes(B_OWNER, at(STUB_OWNER)));
    STATE.a_dest_patched.set(call_bytes(A_DEST, at(STUB_DEST_RDX)));
    STATE.b_dest_patched.set(call_bytes(B_DEST, at(STUB_DEST_RBX)));
    STATE.c_owner_patched.set(call_bytes(C_OWNER, at(STUB_OWNER_REAL)));
    STATE.c_dest_patched.set(call_bytes(C_DEST, at(STUB_DEST_RCX)));
    STATE.installed.set(true);
    let x4 = originals();
    // Destinations first: with only them in, the destination is still X4's player faction.
    let written = swap_site(A_DEST, &x4.a_dest, &STATE.a_dest_patched.get())
        && swap_site(B_DEST, &x4.b_dest, &STATE.b_dest_patched.get())
        && swap_site(C_DEST, &x4.c_dest, &STATE.c_dest_patched.get())
        && swap_site(A_OWNER, &x4.owner_call, &STATE.a_owner_patched.get())
        && swap_site(B_OWNER, &x4.owner_call, &STATE.b_owner_patched.get())
        && write_site(C_OWNER, &x4.c_owner_call, &STATE.c_owner_patched.get());
    if !written {
        STATE.why.set(CText::of(c"site_write"));
        uninstall();
        return false;
    }
    true
}
