//! What the C unit sees of foot people while C code still reads it (tools/dev/rust_shell.py), and its C neighbours:
//! pilot_native's image base, pilot_slots' page allocation, foot doors' walkers, pilot_foot_body's installed flag,
//! cell and counter, the session's tick state.
use core::ffi::c_void;

use x4::c::*;
use x4::data::npc;
use x4::facts::Function;
use x4::patch::CodePage;
use x4::{Address, image};

use super::types::{LAST_SLOT, PAGE_BYTES, SITE_BYTES, STUB_BYTES};
use super::{cell_set, people_install, stub_write};

/// C's hash_ok(X4P(rva), size, sha) on a pinned span.
pub fn pin_holds(pin: &Function) -> bool {
    x4::mem::hash_ok_at(image::p(pin.rva), pin.size, pin.sha())
}

/// A page within rel32 of X4's code from pilot_slots (pslot_alloc_page), None when there is none.
pub fn page_alloc() -> Option<CodePage<PAGE_BYTES>> {
    CodePage::from_c(alloc_page().as_c())
}

/// X4's five bytes after the test as studied (pfppl_original).
pub fn site_original() -> [u8; SITE_BYTES] {
    core::array::from_fn(|i| original_byte(i as c_uint))
}

/// pfppl_write: the stub's bytes into the caller's buffer for the cell at `cell`; their count.
fn stub_into(p: *mut u8, cell: *const u8) -> c_uint {
    let bytes = stub_write::stub_bytes(Address::new(cell as usize));
    slice_mut(p, STUB_BYTES).copy_from_slice(&bytes);
    STUB_BYTES as c_uint
}

/// Write the diagnostic into a caller-owned buffer, returning zero on a failed read.
fn person_row(
    npc: *const u8,
    own: *const u8,
    vtable: usize,
    none: *const c_void,
    out: *mut c_char,
    capacity: usize,
) -> c_int {
    let Some(look) = super::look_read::read(
        Address::new(npc as usize),
        Address::new(own as usize),
        Address::new(vtable),
        Address::new(none as usize),
    ) else {
        return 0;
    };
    row(out, capacity, |row| look.write(row))
}

x4::c_api! {
    module "players/on_foot/pilot_foot_people" prefix x4pfppl;
    functions {
        fn pfppl_write(p: *mut u8, cell: *const Volatile<u8>) -> c_uint = stub_into(p, cell);
        fn pfppl_look(npc: *const u8, own: *const u8, vt: usize, none: *const c_void, out: *mut c_char, capacity: usize) -> c_int =
            person_row(npc, own, vt, none, out, capacity);
        fn pfppl_refresh() = cell_set::refresh();
        fn pfppl_install(on: c_int) = people_install::install(on != 0);
    }
    imports {
        fn pnat_base() -> Address = "pnat_base";
        fn alloc_page() -> Address = "pslot_alloc_page()";
        fn original_byte(i: c_uint) -> u8 = "pfppl_original[i]";
        fn installed() -> c_int = "pfppl_installed";
        fn set_installed(on: c_int) = "(void)(pfppl_installed = on)";
        fn cell() -> u8 = "pfppl_cell";
        fn set_cell(value: u8) = "(void)(pfppl_cell = value)";
        fn cell_address() -> Address = "(unsigned char *)&pfppl_cell";
        fn count_changes() = "(void)InterlockedIncrement64(&pfppl_changes)";
        fn changes_clear() = "(void)(pfppl_changes = 0)";
        fn walker_of(k: c_uint) -> Address = "pfdoor_walker_of(k)";
        fn active() -> c_int = "stats.active";
        fn ui_thread() -> u32 = "ui_thread";
    }
    constants {
        PILOT_SLOTS = LAST_SLOT;
        PVIEW_PAGE = PAGE_BYTES;
        PFPPL_TEST = npc::proposed::pin::MOVE_PLAYER_ON_FOOT_TEST.rva;
        PFPPL_TEST_SIZE = npc::proposed::pin::MOVE_PLAYER_ON_FOOT_TEST.size;
        PFPPL_SITE = npc::proposed::site::MOVE_PLAYER_ON_FOOT_TEST_6BC49A.rva;
        PFPPL_STUB_SIZE = STUB_BYTES;
    }
}
