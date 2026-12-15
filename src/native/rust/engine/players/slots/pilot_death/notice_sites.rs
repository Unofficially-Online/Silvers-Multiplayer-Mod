//! Five post calls and one repair constructor, each pinned and restored independently.
use core::ffi::{CStr, c_int};

use x4::data::{
    bomb, bomb_defused_event, collectable, collectable_ammo, collected_ammo_event, collected_power_up_event,
    component, destructible, destructible_repaired_event, event_source, killed_component_event, signal_leak,
    signal_leak_repaired_event,
};
use x4::hook::Code;
use x4::patch::{self, CodePage};
use x4::{Address, CText, image};

use super::notices::{AMMO, DEFUSED, KILL, LEAK, POWERUP, REPAIRED, SITES};
use super::{c_api, x4_needs};

/// The shared slots page size, checked against PVIEW_PAGE.
pub const PAGE_BYTES: usize = 4096;

/// C's pvehk_did_site: one notice site: X4's call (or constructor) site and its target, the pinned block
/// and its SHA-256, the stub on the slots' near page, the event's vtable and size, the install's state and
/// counts.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct DidSite {
    /// X4's call site.
    pub site: u32,
    /// The call's target (X4's post, or the repair constructor).
    pub target: u32,
    /// The 256 pinned bytes around the site.
    pub block: u32,
    /// The stub's offset on the slots' near page.
    pub stub: u32,
    /// The posted event's vtable.
    pub vtable: u32,
    /// The posted event's size.
    pub size: u32,
    /// The block's SHA-256 (hex).
    pub sha: CText,
    /// The site is patched to the stub.
    pub installed: c_int,
    /// The patched call's bytes.
    pub patched: [u8; 5],
    /// Notices of this kind told to a seated player.
    pub told: i64,
    /// Notices of this kind that came by, anybody's.
    pub seen: i64,
}

/// One notice site, nothing installed or counted yet.
const fn did(
    site: u32,
    target: u32,
    block: u32,
    stub: u32,
    vtable: u32,
    size: u32,
    sha: &'static CStr,
) -> DidSite {
    DidSite {
        site,
        target,
        block,
        stub,
        vtable,
        size,
        sha: CText::of(sha),
        installed: 0,
        patched: [0; 5],
        told: 0,
        seen: 0,
    }
}

/// The notice sites as C's pvehk_did_sites starts them (state.rs holds the live table).
pub const DID_SITES: [DidSite; SITES as usize] = {
    let post = event_source::function::POST_EVENT.rva;
    let mut table = [did(0, 0, 0, 0, 0, 0, c""); SITES as usize];
    table[KILL as usize] = did(
        component::site::KILL_NOTICE_POST_CALL.rva,
        post,
        0x3e5560,
        0x200,
        killed_component_event::global::VTABLE.rva,
        0x28,
        c"abfbe982a41f6af4bd4e6b5fe7628bd8ac1a446479211178c24752f1cc7a1ab2",
    );
    table[LEAK as usize] = did(
        signal_leak::site::REPAIRED_NOTICE_POST_CALL.rva,
        post,
        0x651200,
        0x220,
        signal_leak_repaired_event::global::VTABLE.rva,
        0x28,
        c"e47b2103857684f9d8b6fb5eede8aff7bd159cc515924466edf071e4f24aa10d",
    );
    table[POWERUP as usize] = did(
        collectable::site::POWER_UP_NOTICE_POST_CALL.rva,
        post,
        0x3cc500,
        0x240,
        collected_power_up_event::global::VTABLE.rva,
        0x18,
        c"e8d8a38ea129bbe7be8eb3a79fe644159b2dd77379f0d744ec8bd02ce88c41bf",
    );
    table[AMMO as usize] = did(
        collectable_ammo::site::NOTICE_POST_CALL.rva,
        post,
        0x3cd150,
        0x260,
        collected_ammo_event::global::VTABLE.rva,
        0x28,
        c"417a8accead609baa50b184fbeb8a5e94ceefc95af5896476e1a8fb9309a96f8",
    );
    table[DEFUSED as usize] = did(
        bomb::site::DEFUSED_NOTICE_POST_CALL.rva,
        post,
        0x846880,
        0x2a0,
        bomb_defused_event::global::VTABLE.rva,
        0x20,
        c"79db70aa9d92b41e6b26addb92d2e0a526e8572d56e6c17ae55e715085c9877b",
    );
    table[REPAIRED as usize] = did(
        destructible::proposed::site::REPAIRED_NOTICE_CTOR_CALL.rva,
        destructible_repaired_event::proposed::rva::CONSTRUCT,
        0x518100,
        0x280,
        destructible_repaired_event::global::VTABLE.rva,
        0x28,
        c"cee9e10334bbbcff93e5bbc93f0a311acf88b620f57530b4eac0c52f407ee3fe",
    );
    table
};

/// Resolve a field of the current site against pilot native's image.
fn address(rva: u32) -> Address {
    image::address_in(c_api::native_base(), rva)
}

/// The repair constructor needs the caller's actor in the fourth argument before the jump.
fn install_repair(i: u32) -> bool {
    if c_api::repair_pin() == 0 {
        return false;
    }
    let target = address(c_api::notice_target(i));
    let rva = c_api::notice_site(i);
    let original = patch::call_bytes(patch::rel32(address(rva), target));
    if !image::bytes_are_in(c_api::native_base(), rva, &original) {
        return false;
    }
    let Some(page) = CodePage::<PAGE_BYTES>::from_c(c_api::page().as_c()) else {
        return false;
    };
    let stub = c_api::notice_stub(i);
    let head = x4_needs::repair_actor();
    let hook = Code::from_c(c_api::repair_hook()).expect("repair hook");
    if !page.write(|out| out.copy(stub, &head) && out.jump(stub + head.len() as u32, hook)) {
        return false;
    }
    let dest = c_api::page().offset(stub as usize);
    let call = patch::call_bytes(patch::rel32(address(rva), dest));
    c_api::notice_patch_bytes(i).store_plain(call);
    patch::swap_block(c_api::native_base(), rva, &original, &call)
}

/// An unrecognised site does not prevent the remaining notices from being installed.
pub fn install() {
    if c_api::page().is_null() || c_api::events_more() == 0 || c_api::kill_pin() == 0 {
        return;
    }
    for i in 0..SITES {
        if c_api::notice_installed(i) != 0 || c_api::notice_pin(i) == 0 {
            continue;
        }
        let ok = if i == REPAIRED { install_repair(i) } else { c_api::notice_patch(i) != 0 };
        if ok {
            c_api::notice_set(i, 1);
        }
    }
}

/// Clear each installed flag only when the original call has been restored.
pub fn restore() {
    for i in 0..SITES {
        if c_api::notice_installed(i) != 0 && c_api::notice_unpatch(i) != 0 {
            c_api::notice_set(i, 0);
        }
    }
}
