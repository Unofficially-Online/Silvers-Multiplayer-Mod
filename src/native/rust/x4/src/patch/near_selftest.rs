//! What x4/tests/test_x4_near.c drives (core B4b): the near-page code writer, the saving stub, unwind entries, the
//! 16-byte block swap and the plain code write, used as a module uses them, on the C test's stand-in image and
//! pages. The C test compares every byte with the C modules' own functions (psnd_stub, pview_abs_jump,
//! pres_warn_stub, pview_cas) and runs the stubs.
use core::ffi::{c_int, c_void};
use core::sync::atomic::{AtomicU32, Ordering};

use super::block::{call_bytes, jump_bytes, rel32, swap_block, write_code, write_jump};
use super::code::CodePage;
use super::page::OwnPage;
use super::saving::{Answer, Entry, StubBytes, saving_stub_into};
use super::unwind::{UnwindOp, add_unwind};
use crate::address::Address;
use crate::facts::{self, SiteKind};
use crate::ffi;
use crate::guard::{self, Filter};
use crate::hook::Code;
use crate::image;

/// The near page's size (C's PVIEW_PAGE).
const PAGE: usize = 0x1000;
/// The stand-in image's site the page search starts from (test_x4_near.c's XN_SITE).
const SITE: facts::Site = facts::Site::new(0x1004, &[], None, 0x1100, SiteKind::Call, 0);
/// C's PSND_STUB_ROOM.
const STUB_ROOM: usize = 0xc0;
/// A room the saving stub fills exactly at its longest (16 + 16 bytes copied, an answer stored): no jump after it.
const TIGHT_ROOM: usize = 0xb0;
/// The rule's argument that makes it fault (an access violation the test's guard catches through the stub).
const FAULT: u64 = 0xdead;
/// An unmapped address the faulting rule reads.
const UNMAPPED: usize = 0x10;

static RULE_CALLS: AtomicU32 = AtomicU32::new(0);

/// The page as a module's state keeps it.
fn page(at: *mut u8) -> Option<CodePage<PAGE>> {
    CodePage::<PAGE>::from_c(at)
}

/// The saving stub through `saving_stub_into` with C's psnd_stub arguments; 0 where C answers 0.
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_stub(
    out: *mut u8,
    room: u32,
    load: *const u8,
    load_size: u32,
    call: *const c_void,
    answer: c_int,
    at_entry: c_int,
    tail: *const u8,
    tail_size: u32,
    resume: *const u8,
) -> u32 {
    let (Some(answer), Some(call)) = (Answer::from_c(answer), Code::from_c(call)) else {
        return 0;
    };
    saving_stub_into(
        ffi::slice_mut(out, room as usize),
        ffi::slice(load, load_size as usize),
        call,
        answer,
        Entry::from_c(at_entry),
        ffi::slice(tail, tail_size as usize),
        Address::new(resume as usize),
    ) as u32
}

/// `StubBytes` (room 0xc0, or 0xb0 when `tight`): the saving stub, then a jump to `after`; its bytes into `out`
/// (0xc0 bytes). The length; 0 when `saving` refuses; the stub's own length with `refused` set when the jump
/// did not fit.
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_stub_jump(
    tight: c_int,
    load: *const u8,
    load_size: u32,
    call: *const c_void,
    at_entry: c_int,
    tail: *const u8,
    tail_size: u32,
    resume: *const u8,
    after: *const u8,
    out: *mut u8,
    refused: *mut c_int,
) -> u32 {
    fn run<const ROOM: usize>(
        (load, tail): (&[u8], &[u8]),
        call: Code,
        entry: Entry,
        (resume, after): (Address, Address),
        out: &mut [u8],
        refused: *mut c_int,
    ) -> u32 {
        let Some(mut stub) = StubBytes::<ROOM>::saving(load, call, Answer::SavedRax, entry, tail, resume)
        else {
            return 0;
        };
        ffi::put(refused, c_int::from(!stub.then_jump(after)));
        out[..stub.bytes().len()].copy_from_slice(stub.bytes());
        stub.bytes().len() as u32
    }
    let Some(call) = Code::from_c(call) else {
        return 0;
    };
    let (load, tail) = (ffi::slice(load, load_size as usize), ffi::slice(tail, tail_size as usize));
    let (resume, after) = (Address::new(resume as usize), Address::new(after as usize));
    let out = ffi::slice_mut(out, STUB_ROOM);
    let entry = Entry::from_c(at_entry);
    if tight != 0 {
        run::<TIGHT_ROOM>((load, tail), call, entry, (resume, after), out, refused)
    } else {
        run::<STUB_ROOM>((load, tail), call, entry, (resume, after), out, refused)
    }
}

/// One write session on the page at `at`: 0 fill_int3(offset, length), 1 copy(offset, bytes[length]), 2
/// jump(offset, target), 3 jump_back(offset, target), 4 trampoline(offset, bytes[length], target), 5
/// count_and_return(offset, the word at target), 6 a body that fills and then refuses, 7 int3 over 0x40 then a jump
/// to target (C's pres_stop_install session); 8 / 9 region_camera's restoring session: int3 over (offset, length),
/// then the body refuses (8) or passes (9). The session's answer.
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_write(
    at: *mut u8,
    op: c_int,
    offset: u32,
    length: u32,
    bytes: *const u8,
    target: *mut u8,
) -> c_int {
    let Some(page) = page(at) else {
        return 0;
    };
    let bytes = ffi::slice(bytes, length as usize);
    let address = Address::new(target as usize);
    let code = Code::from_c(target.cast_const().cast());
    if op == 8 || op == 9 {
        return c_int::from(page.write_restoring(|writer| writer.fill_int3(offset, length) && op == 9));
    }
    c_int::from(page.write(|writer| match op {
        0 => writer.fill_int3(offset, length),
        1 => writer.copy(offset, bytes),
        2 => code.is_some_and(|code| writer.jump(offset, code)),
        3 => writer.jump_back(offset, address),
        4 => writer.trampoline(offset, bytes, address),
        5 => {
            OwnPage::<8>::from_c(target).is_some_and(|word| writer.count_and_return(offset, word.word::<0>()))
        }
        6 => {
            writer.fill_int3(offset, length);
            false
        }
        7 => writer.fill_int3(offset, 0x40) && code.is_some_and(|code| writer.jump(offset, code)),
        _ => false,
    }))
}

/// The page's reads: 0 address_at(offset) (0 for None), 1 holds(offset, bytes[length]), 2 holds_jump(offset,
/// target).
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_page(
    at: *mut u8,
    op: c_int,
    offset: u32,
    length: u32,
    bytes: *const u8,
    target: *const c_void,
) -> usize {
    let Some(page) = page(at) else {
        return 0;
    };
    match op {
        0 => page.address_at(offset).map_or(0, Address::value),
        1 => usize::from(page.holds(offset, ffi::slice(bytes, length as usize))),
        2 => usize::from(Code::from_c(target).is_some_and(|code| page.holds_jump(offset, code))),
        _ => 0,
    }
}

/// CodePage::near from the stand-in site, the first `refuse` candidates refused; the page (null when none);
/// `shown` = how many candidates `accept` saw, `first_refused` = the first refused one.
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_near(
    refuse: u32,
    shown: *mut u32,
    first_refused: *mut *mut u8,
) -> *mut u8 {
    let mut count = 0u32;
    let mut first: *mut u8 = core::ptr::null_mut();
    let site = image::address(SITE.rva);
    let found = CodePage::<PAGE>::near(&SITE, |page| {
        count += 1;
        if count <= refuse {
            if first.is_null() {
                first = page.as_c();
            }
            return false;
        }
        page.address_at(0).is_some_and(|start| {
            let d = rel32(site, start);
            d > i64::from(i32::MIN) && d < i64::from(i32::MAX)
        })
    });
    ffi::put(shown, count);
    ffi::put(first_refused, first);
    found.map_or(core::ptr::null_mut(), CodePage::as_c)
}

/// swap_block on the image at `base` (expected and value of their own lengths).
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_swap(
    base: *mut u8,
    rva: u32,
    expected: *const u8,
    expected_size: u32,
    value: *const u8,
    value_size: u32,
) -> c_int {
    c_int::from(swap_block(
        Address::new(base as usize),
        rva,
        ffi::slice(expected, expected_size as usize),
        ffi::slice(value, value_size as usize),
    ))
}

/// `count` successful increments of the 32-bit counter at `rva` of the image at `base` by swap_block (re-read and
/// retried on a lost race); the attempts it took.
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_swap_count(base: *mut u8, rva: u32, count: u32) -> u64 {
    let base = Address::new(base as usize);
    let (mut done, mut attempts) = (0u32, 0u64);
    while done < count {
        let current: [u8; 4] = image::bytes_in(base, rva);
        let next = u32::from_le_bytes(current).wrapping_add(1).to_le_bytes();
        attempts += 1;
        if swap_block(base, rva, &current, &next) {
            done += 1;
        }
    }
    attempts
}

/// write_code(at, bytes[size]).
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_write_code(at: *mut u8, bytes: *const u8, size: u32) -> c_int {
    c_int::from(write_code(Address::new(at as usize), ffi::slice(bytes, size as usize)))
}

/// rel32(site, to).
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_rel32(site: *const u8, to: *const u8) -> i64 {
    rel32(Address::new(site as usize), Address::new(to as usize))
}

/// The bytes of 0 call_bytes(rel), 1 jump_bytes(rel) (5 into out), 2 write_jump(out[size], rel) (its answer).
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_bytes(kind: c_int, rel: i64, out: *mut u8, size: u32) -> c_int {
    let out = ffi::slice_mut(out, size as usize);
    match kind {
        0 | 1 if out.len() >= 5 => {
            out[..5].copy_from_slice(&if kind == 0 { call_bytes(rel) } else { jump_bytes(rel) });
            1
        }
        2 => c_int::from(write_jump(out, rel)),
        _ => 0,
    }
}

/// UnwindOp::saving_stub(entry) into `out` (9 of C's unwind_op_t); the size of one UnwindOp.
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_ops(at_entry: c_int, out: *mut UnwindOp) -> u32 {
    let ops = UnwindOp::saving_stub(Entry::from_c(at_entry));
    ffi::slice_mut(out, ops.len()).copy_from_slice(&ops);
    size_of::<UnwindOp>() as u32
}

/// add_unwind of the code at `begin`: ops 0 none, 1 the saving stub's at a function's start, 2 in a body.
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_unwind(
    base: *mut u8,
    begin: *mut u8,
    size: u32,
    site: u32,
    ops: c_int,
) -> c_int {
    let saving = |entry| UnwindOp::saving_stub(entry);
    let (start, body) = (saving(Entry::FunctionStart), saving(Entry::Body));
    let ops: &[UnwindOp] = match ops {
        1 => &start,
        2 => &body,
        _ => &[],
    };
    c_int::from(add_unwind(
        Address::new(base as usize),
        c"x4_near_selftest",
        Address::new(begin as usize),
        size,
        site,
        ops,
    ))
}

/// The image reads: 0 bytes_are_in(base, rva, bytes[size]), 1 bytes_in::<5>(base, rva) into out.
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_image(
    base: *mut u8,
    rva: u32,
    op: c_int,
    bytes: *mut u8,
    size: u32,
) -> c_int {
    let base = Address::new(base as usize);
    match op {
        0 => c_int::from(image::bytes_are_in(base, rva, ffi::slice(bytes, size as usize))),
        1 => {
            ffi::slice_mut(bytes, 5).copy_from_slice(&image::bytes_in::<5>(base, rva));
            1
        }
        _ => 0,
    }
}

/// A word on a page of 8 bytes at `at`: 0 get, 1 set(value) (then get).
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_word(at: *mut u8, op: c_int, value: u64) -> u64 {
    let Some(word) = OwnPage::<8>::from_c(at).map(OwnPage::word::<0>) else {
        return 0;
    };
    if op == 1 {
        word.set(value);
    }
    word.get()
}

/// The rule a saving stub calls: rcx * 3 + rdx, counted; reading an unmapped address when rcx is FAULT.
extern "C" fn rule(first: u64, second: u64) -> u64 {
    RULE_CALLS.fetch_add(1, Ordering::SeqCst);
    if first == FAULT {
        // SAFETY: deliberately faults (an access violation) for the guard test; nothing is changed.
        return unsafe { (UNMAPPED as *const u64).read_volatile() };
    }
    first.wrapping_mul(3).wrapping_add(second)
}

/// The rule's code (what the C test's stubs call) and how often it ran.
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_rule(calls: *mut u32) -> *const c_void {
    ffi::put(calls, RULE_CALLS.load(Ordering::SeqCst));
    type Rule = extern "C" fn(u64, u64) -> u64;
    Code::of::<Rule>(rule).as_c()
}

/// Call the stub at `stub` as a function of (rcx, rdx) inside an access-violation guard: its answer, or u64::MAX
/// when the guard caught a fault (the unwind passed through the stub's entry).
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_guarded(stub: *mut u8, first: u64, second: u64) -> u64 {
    type Stub = extern "C" fn(u64, u64) -> u64;
    let Some(call) = Address::new(stub as usize).as_c_fn::<Stub>() else {
        return 0;
    };
    guard::catch(Filter::AccessViolation, || call(first, second)).unwrap_or(u64::MAX)
}

// ---- Part 2: the virtual-call shim, frame walks, fault registers, X4 locks, the interlocked decrement ----

/// The shim's slot (the kill guard's: 0x1408 = slot 641).
const SHIM_SLOT: facts::Slot = facts::Slot(641);
static SHIM_QUERIES: AtomicU32 = AtomicU32::new(0);

/// The shim's query: the object's second word (nonzero answers the call here), counted.
extern "C" fn shim_query(object: *mut u8) -> c_int {
    SHIM_QUERIES.fetch_add(1, Ordering::SeqCst);
    Address::new(object as usize).offset(8).read::<u32>().map_or(0, |word| word as c_int)
}

crate::virtual_call_shim!(shim_entry, query = shim_query, slot = SHIM_SLOT);

/// The shim's code (what the C test's near-page jump reaches) and how often its query ran.
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_shim(queries: *mut u32) -> *const c_void {
    ffi::put(queries, SHIM_QUERIES.load(Ordering::SeqCst));
    Code::of::<unsafe extern "C" fn()>(shim_entry).as_c()
}

/// FrameWalk::here from this function: steps until Rip is `stop`; the steps taken (0: not found in 16), and
/// `rsp_ok` set when register(Rsp) and rsp() agree on every frame.
#[unsafe(no_mangle)]
#[inline(never)]
pub extern "C" fn x4_near_selftest_walk_here(stop: u64, rsp_ok: *mut c_int) -> u32 {
    let mut walk = crate::guard::FrameWalk::here();
    let mut agree = true;
    for steps in 1..=16u32 {
        if !walk.step() || walk.rip() == 0 {
            break;
        }
        agree &= walk.register(crate::Register::Rsp) == walk.rsp();
        if walk.rip() == stop {
            ffi::put(rsp_ok, c_int::from(agree));
            return steps;
        }
    }
    0
}

static FAULT_SEEN: [core::sync::atomic::AtomicU64; 8] = [const { core::sync::atomic::AtomicU64::new(0) }; 8];

/// The filter: rcx, rdx, r8, r9 of the fault; its Rip and Rsp; Rip and Rsp after one step of a walk from it.
fn record_fault(info: &crate::guard::ExceptionInfo) -> crate::guard::Verdict {
    use crate::Register::{R8, R9, Rcx, Rdx};
    let mut walk = info.frames();
    let before = (walk.rip(), walk.rsp());
    let stepped = walk.step();
    let seen = [
        info.register(Rcx),
        info.register(Rdx),
        info.register(R8),
        info.register(R9),
        before.0,
        before.1,
        if stepped { walk.rip() } else { 0 },
        walk.rsp(),
    ];
    for (slot, value) in FAULT_SEEN.iter().zip(seen) {
        slot.store(value, Ordering::SeqCst);
    }
    crate::guard::Verdict::Handle
}

/// Call `code` (a C function that faults) inside a guard whose filter records the fault (8 words into `out`, see
/// record_fault); 1 when the guard caught it.
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_fault(code: *const c_void, out: *mut u64) -> c_int {
    type Faulty = extern "C" fn();
    let Some(call) = Address::new(code as usize).as_c_fn::<Faulty>() else {
        return 0;
    };
    let caught = guard::catch(Filter::Custom(record_fault), || call()).is_err();
    for (i, slot) in FAULT_SEEN.iter().enumerate() {
        ffi::slice_mut(out, FAULT_SEEN.len())[i] = slot.load(Ordering::SeqCst);
    }
    c_int::from(caught)
}

/// X4Lock::leave_if_owned on the CRITICAL_SECTION at `section`.
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_leave(section: *mut c_void) -> c_int {
    c_int::from(crate::sync::X4Lock::at(Address::new(section as usize)).leave_if_owned())
}

/// Address::decrement_i32 on the LONG at `at`.
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_decrement(at: *mut i32) -> i32 {
    Address::new(at as usize).decrement_i32()
}

/// cas_block at `at`: 1 swapped, 0 not (the bytes found into `found`), -1 refused (misaligned).
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_cas(
    at: *mut u8,
    expected: *const u8,
    value: *const u8,
    found: *mut u8,
) -> c_int {
    let expected: [u8; 16] = ffi::slice(expected, 16).try_into().unwrap_or([0; 16]);
    let value: [u8; 16] = ffi::slice(value, 16).try_into().unwrap_or([0; 16]);
    match super::block::cas_block(Address::new(at as usize), expected, value) {
        None => -1,
        Some(seen) => {
            ffi::slice_mut(found, 16).copy_from_slice(&seen);
            c_int::from(seen == expected)
        }
    }
}

/// protect_code(at, size, protect): the old protection, or u32::MAX when refused; flush_code after.
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_protect(at: *mut u8, size: usize, protect: u32) -> u32 {
    let address = Address::new(at as usize);
    let old = super::block::protect_code(address, size, protect).unwrap_or(u32::MAX);
    super::block::flush_code(address, size);
    old
}

/// swap_code at `at` of width `size` (1, 2, 4 or 8 bytes; the low bytes of `expected` / `value`): whether the word held
/// `expected` (and now holds `value`); -1 for another width.
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_swap_code(at: *mut u8, size: u32, expected: u64, value: u64) -> c_int {
    let at = Address::new(at as usize);
    match size {
        1 => c_int::from(super::block::swap_code(at, expected as u8, value as u8)),
        2 => c_int::from(super::block::swap_code(at, expected as u16, value as u16)),
        4 => c_int::from(super::block::swap_code(at, expected as u32, value as u32)),
        8 => c_int::from(super::block::swap_code(at, expected, value)),
        _ => -1,
    }
}

/// cas_bytes(rva900, expected[n], value[m]): 1 written, 0 not.
#[unsafe(no_mangle)]
pub extern "C" fn x4_near_selftest_cas_bytes(
    rva900: u32,
    expected: *const u8,
    n: u32,
    value: *const u8,
    m: u32,
) -> c_int {
    c_int::from(super::block::cas_bytes(
        rva900,
        ffi::slice(expected, n as usize),
        ffi::slice(value, m as usize),
    ))
}
