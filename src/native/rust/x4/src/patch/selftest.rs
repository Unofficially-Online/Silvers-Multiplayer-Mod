//! What x4/tests/test_x4_patch.c drives: patch sites, a set, our pages and the thunk slots used exactly as a module
//! uses them, on the C test's stand-in image (its code at the RVAs below, which are the test's, not X4's). The C
//! test aims C twins from the same facts and compares records, bytes, the installed list and what the code calls.
use core::ffi::{CStr, c_char, c_int, c_void};
use core::sync::atomic::{AtomicU32, AtomicUsize, Ordering};

use super::page::{OwnPage, Stub};
use super::set::Set;
use super::site::{RECORD_LAYOUT, Site};
use crate::address::Address;
use crate::facts::{self, SiteKind};
use crate::global::{Global, Table};
use crate::hook::Code;
use crate::thunk;

const OWNER: &CStr = c"x4_patch_selftest";
/// The stand-in image's sites: a call of 0x1100 at 0x1004, `call [rax+0x15f8]` at 0x1207, a load of the global at
/// 0x2000 at 0x1300, three more calls of 0x1100 for the set, and one at 0x180e whose registers a thunk changes.
const CALL: facts::Site = facts::Site::new(0x1004, &[], None, 0x1100, SiteKind::Call, 0);
const THROUGH: facts::Site =
    facts::Site::new(0x1207, &[0xff, 0x90, 0xf8, 0x15, 0x00, 0x00], None, 0, SiteKind::CallThrough, 0);
const LOAD: facts::Site = facts::Site::new(0x1300, &[], None, 0x2000, SiteKind::Load, 0x05);
const SET: [facts::Site; 3] = [
    facts::Site::new(0x1404, &[], None, 0x1100, SiteKind::Call, 0),
    facts::Site::new(0x1504, &[], None, 0x1100, SiteKind::Call, 0),
    facts::Site::new(0x1604, &[], None, 0x1100, SiteKind::Call, 0),
];
const REGISTERS: facts::Site = facts::Site::new(0x180e, &[], None, 0x1100, SiteKind::Call, 0);
const PAGE_BYTES: usize = 0x1000;
/// The page's words: the call-through's code, the load's pointer, and the second of each for the rewrites.
const THROUGH_WORD: usize = 0;
const LOAD_WORD: usize = 8;
const SECOND_WORD: usize = 16;
/// What the rewritten load reads from our word (a stand-in for an X4 global's pointer).
const LOADED: usize = 0x1234_5678_9abc;
/// A record of ours on the page (`OwnPage::address_at`).
const RECORD: usize = 0x800;

/// The sites as a module's state keeps them (16-aligned, the rule for state C reads).
#[repr(C, align(16))]
struct Sites {
    call: Site,
    through: Site,
    load: Site,
    /// A call's fact aimed as a call-through: the C library leaves it empty, every call refuses.
    wrong: Site,
    set: [Site; 3],
    /// A call that reaches a register thunk (thunk.rs's demonstration: rax = 2 rcx + rdx).
    registers: Site,
}

static SITES: Sites = Sites {
    call: Site::new(),
    through: Site::new(),
    load: Site::new(),
    wrong: Site::new(),
    set: [const { Site::new() }; 3],
    registers: Site::new(),
};
static PAGE: Global<Option<OwnPage<PAGE_BYTES>>> = Global::new(None);
static STUB: Global<Option<Stub<PAGE_BYTES>>> = Global::new(None);
static STUB_SECOND: Global<Option<Stub<PAGE_BYTES>>> = Global::new(None);
static STUB_REGISTERS: Global<Option<Stub<PAGE_BYTES>>> = Global::new(None);

/// The hooks X4's (stand-in) code reaches, with the signatures of the calls it makes.
type Returns = extern "C" fn() -> c_int;
type TakesObject = extern "C" fn(*mut c_void) -> c_int;
/// A register thunk takes no arguments: it reads and writes the site's registers.
type RegisterThunk = unsafe extern "C" fn();
static CALLS: AtomicU32 = AtomicU32::new(0);
static OBJECT: AtomicUsize = AtomicUsize::new(0);

/// The call site's hook (exported: the C test compares its address with Code::of's and names it in a recipe).
#[unsafe(no_mangle)]
pub extern "C" fn x4_patch_selftest_call_hook() -> c_int {
    CALLS.fetch_add(1, Ordering::SeqCst);
    7
}

extern "C" fn call_hook_second() -> c_int {
    CALLS.fetch_add(1, Ordering::SeqCst);
    8
}

extern "C" fn through_hook(object: *mut c_void) -> c_int {
    OBJECT.store(object as usize, Ordering::SeqCst);
    9
}

extern "C" fn through_hook_second(object: *mut c_void) -> c_int {
    OBJECT.store(object as usize, Ordering::SeqCst);
    10
}

fn site(which: c_int) -> Option<&'static Site> {
    match which {
        0 => Some(&SITES.call),
        1 => Some(&SITES.through),
        2 => Some(&SITES.load),
        3 => Some(&SITES.wrong),
        4..=6 => Some(&SITES.set[(which - 4) as usize]),
        7 => Some(&SITES.registers),
        _ => None,
    }
}

fn fact(which: c_int) -> Option<&'static facts::Site> {
    match which {
        0 | 3 => Some(&CALL),
        1 => Some(&THROUGH),
        2 => Some(&LOAD),
        4..=6 => Some(&SET[(which - 4) as usize]),
        7 => Some(&REGISTERS),
        _ => None,
    }
}

/// Aim every site as a module does on each use; without targets only X4's bytes are built.
fn aim(targets: bool) {
    let page = PAGE.get().filter(|_| targets);
    let stub = STUB.get().filter(|_| targets).map(Stub::code);
    SITES.call.aim_call(&CALL, OWNER, stub);
    SITES.through.aim_call_through(&THROUGH, OWNER, page.map(OwnPage::word::<THROUGH_WORD>));
    SITES.load.aim_load(&LOAD, OWNER, page.map(OwnPage::word::<LOAD_WORD>));
    SITES.wrong.aim_call_through(&CALL, OWNER, page.map(OwnPage::word::<THROUGH_WORD>));
    for (site, fact) in SITES.set.iter().zip(&SET) {
        site.aim_call(fact, OWNER, stub);
    }
    SITES.registers.aim_call(&REGISTERS, OWNER, STUB_REGISTERS.get().filter(|_| targets).map(Stub::code));
}

/// Our page and the two stubs, found as a module finds them: aimed first, then every site must reach.
#[unsafe(no_mangle)]
pub extern "C" fn x4_patch_selftest_prepare() -> c_int {
    aim(false);
    if PAGE.get().is_none() {
        PAGE.set(OwnPage::near(&CALL, |page| {
            SITES.through.reaches(page.word::<THROUGH_WORD>())
                && SITES.load.reaches(page.word::<LOAD_WORD>())
                && SITES.through.reaches(page.word::<SECOND_WORD>())
                && SITES.load.reaches(page.word::<SECOND_WORD>())
        }));
        let Some(page) = PAGE.get() else { return 0 };
        page.word::<THROUGH_WORD>().store_code(Code::of::<TakesObject>(through_hook));
        page.word::<LOAD_WORD>().store_address(Address::new(LOADED));
        page.word::<SECOND_WORD>().store_code(Code::of::<TakesObject>(through_hook_second));
        if page.word::<LOAD_WORD>().address() != Address::new(LOADED)
            || page.address_at::<RECORD>().value() != page.as_c() as usize + RECORD
            || !page.word::<THROUGH_WORD>().holds_code(Code::of::<TakesObject>(through_hook))
        {
            return 0;
        }
    }
    let every_call_reaches =
        |code: Code| SITES.call.reaches(code) && SITES.set.iter().all(|s| s.reaches(code));
    if STUB.get().is_none() {
        STUB.set(Stub::near(&CALL, Code::of::<Returns>(x4_patch_selftest_call_hook), every_call_reaches));
    }
    if STUB_SECOND.get().is_none() {
        STUB_SECOND.set(Stub::near(&CALL, Code::of::<Returns>(call_hook_second), every_call_reaches));
    }
    if STUB_REGISTERS.get().is_none() {
        let thunk = Code::of::<RegisterThunk>(thunk::x4_thunk_demo_entry);
        STUB_REGISTERS.set(Stub::near(&REGISTERS, thunk, |code| SITES.registers.reaches(code)));
    }
    c_int::from(STUB.get().is_some() && STUB_SECOND.get().is_some() && STUB_REGISTERS.get().is_some())
}

#[unsafe(no_mangle)]
pub extern "C" fn x4_patch_selftest_aim(targets: c_int) {
    aim(targets != 0);
}

/// The site's record as C sees it (null for an unknown index).
#[unsafe(no_mangle)]
pub extern "C" fn x4_patch_selftest_site(which: c_int) -> *mut c_void {
    // As c_api's state getters show a module's sites to C (one site, and a run of them).
    match which {
        4..=6 => crate::c::field_pointer::<[Site; 3], _>(&SITES.set)
            .cast::<Site>()
            .wrapping_add((which - 4) as usize)
            .cast(),
        _ => {
            site(which).map_or(core::ptr::null_mut(), |site| crate::c::field_pointer::<Site, _>(site).cast())
        }
    }
}

/// The Rust fact the site is aimed from, which C reads as its own x4_site.
#[unsafe(no_mangle)]
pub extern "C" fn x4_patch_selftest_fact(which: c_int) -> *const c_void {
    fact(which).map_or(core::ptr::null(), |fact| (fact as *const facts::Site).cast())
}

#[unsafe(no_mangle)]
pub extern "C" fn x4_patch_selftest_owner() -> *const c_char {
    OWNER.as_ptr()
}

/// Where the site is aimed (`second`: where it is rewritten to): our stub's start or a word of our page.
#[unsafe(no_mangle)]
pub extern "C" fn x4_patch_selftest_target(which: c_int, second: c_int) -> *const c_void {
    let (Some(page), Some(stub), Some(stub_second)) = (PAGE.get(), STUB.get(), STUB_SECOND.get()) else {
        return core::ptr::null();
    };
    let word = |offset_second: bool, word: super::Word| {
        if offset_second {
            page.word::<SECOND_WORD>().as_c().cast_const().cast()
        } else {
            word.as_c().cast_const().cast()
        }
    };
    match which {
        0 | 4..=6 => (if second != 0 { stub_second } else { stub }).code().as_c(),
        7 => STUB_REGISTERS.get().map_or(core::ptr::null(), |stub| stub.code().as_c()),
        1 | 3 => word(second != 0, page.word::<THROUGH_WORD>()),
        2 => word(second != 0, page.word::<LOAD_WORD>()),
        _ => core::ptr::null(),
    }
}

/// One operation on one site: 0 install, 1 state (C's -1/0/1), 2 owned, 3 restore, 4 installed, 5 aimed,
/// 6 rewrite to the second target. -2 for an unknown site or operation.
#[unsafe(no_mangle)]
pub extern "C" fn x4_patch_selftest_op(which: c_int, op: c_int) -> c_int {
    let Some(site) = site(which) else { return -2 };
    match op {
        0 => c_int::from(site.install()),
        1 => site.state().to_c(),
        2 => c_int::from(site.owned()),
        3 => c_int::from(site.restore()),
        4 => c_int::from(site.installed()),
        5 => c_int::from(site.aimed()),
        6 => c_int::from(rewrite(which, site)),
        _ => -2,
    }
}

fn rewrite(which: c_int, site: &Site) -> bool {
    let (Some(page), Some(stub_second)) = (PAGE.get(), STUB_SECOND.get()) else { return false };
    match which {
        0 | 4..=6 => site.rewrite_call(stub_second.code()),
        1 | 3 => site.rewrite_call_through(page.word::<SECOND_WORD>()),
        2 => site.rewrite_load(page.word::<SECOND_WORD>()),
        _ => false,
    }
}

/// The three set sites as a set (`in_order` 1: in order, 0: all or none): 0 install, 1 owned,
/// 2 owned_slice(first, count), 3 restore.
#[unsafe(no_mangle)]
pub extern "C" fn x4_patch_selftest_set(in_order: c_int, op: c_int, first: u32, count: u32) -> c_int {
    let set = if in_order != 0 { Set::in_order(&SITES.set) } else { Set::all_or_none(&SITES.set) };
    match op {
        0 => c_int::from(set.install()),
        1 => c_int::from(set.owned()),
        2 => c_int::from(set.owned_slice(first as usize, count as usize)),
        3 => c_int::from(set.restore()),
        _ => -2,
    }
}

/// How often the call hooks ran.
#[unsafe(no_mangle)]
pub extern "C" fn x4_patch_selftest_calls() -> u32 {
    CALLS.load(Ordering::SeqCst)
}

/// The object the last call-through hook was given (X4's rcx).
#[unsafe(no_mangle)]
pub extern "C" fn x4_patch_selftest_object() -> *mut c_void {
    OBJECT.load(Ordering::SeqCst) as *mut c_void
}

/// `Code::of` of the exported call hook (the C test compares it with the function's own address).
#[unsafe(no_mangle)]
pub extern "C" fn x4_patch_selftest_code_of() -> *const c_void {
    Code::of::<Returns>(x4_patch_selftest_call_hook).as_c()
}

/// A page searched near the call site that refuses the first `refuse` candidates: the page, how many it was
/// shown, and the first one refused (released again).
#[unsafe(no_mangle)]
pub extern "C" fn x4_patch_selftest_near(
    refuse: u32,
    shown: *mut u32,
    first_refused: *mut *mut u8,
) -> *mut u8 {
    let mut count = 0u32;
    let mut first: *mut u8 = core::ptr::null_mut();
    let page = OwnPage::<PAGE_BYTES>::near(&CALL, |page| {
        count += 1;
        if count <= refuse {
            if first.is_null() {
                first = page.as_c();
            }
            return false;
        }
        SITES.call.reaches(page.word::<0>())
    });
    crate::ffi::put(shown, count);
    crate::ffi::put(first_refused, first);
    page.map_or(core::ptr::null_mut(), OwnPage::as_c)
}

/// A slot of the gate's thunk page: 0 ready, 1 prepare_unwind, 2 its code, 3 its dispatch, 4 its original as an
/// X4 function of no arguments, 5 the page size.
#[unsafe(no_mangle)]
pub extern "C" fn x4_patch_selftest_thunk(offset: u32, what: c_int) -> usize {
    let slot = thunk::Slot::at(offset);
    let address = |code: Option<Code>| code.map_or(0, |code| code.as_c() as usize);
    match what {
        0 => usize::from(slot.ready()),
        1 => usize::from(slot.prepare_unwind()),
        2 => address(slot.code()),
        3 => address(slot.dispatch()),
        4 => address(slot.original::<Returns>().map(Code::of)),
        5 => thunk::PAGE_SIZE as usize,
        _ => usize::MAX,
    }
}

/// The layouts C compares: x4_patch_site (size, alignment, every field's offset) and x4_site.
#[unsafe(no_mangle)]
pub static x4_patch_site_layout: Table<[u32; 15]> = Table(RECORD_LAYOUT);
#[unsafe(no_mangle)]
pub static x4_site_layout: Table<[u32; 9]> = Table([
    size_of::<facts::Site>() as u32,
    align_of::<facts::Site>() as u32,
    core::mem::offset_of!(facts::Site, rva) as u32,
    core::mem::offset_of!(facts::Site, length) as u32,
    core::mem::offset_of!(facts::Site, original) as u32,
    core::mem::offset_of!(facts::Site, within) as u32,
    core::mem::offset_of!(facts::Site, target) as u32,
    core::mem::offset_of!(facts::Site, kind) as u32,
    core::mem::offset_of!(facts::Site, modrm) as u32,
]);
