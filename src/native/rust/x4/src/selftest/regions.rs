//! Batch R4, read back by test_x4_near.c (x4/tests/test_x4_near_regions.h) against the C modules' own code: a code
//! region of run-time size near an image stand-in (uiguard_alloc) and one above it (udv_alloc_page), their write
//! session (uiguard_region_write, udv_arm), an export table and one entry swapped (ux_directory, ux_set_entry),
//! blocks of the C heap (malloc / realloc / free of userdata's strings).
use core::ffi::{CStr, c_char, c_int, c_void};

use crate::Address;
use crate::crt::CBlock;
use crate::exports::{ExportEntry, ExportTable};
use crate::ffi;
use crate::hook::Code;
use crate::patch::CodeRegion;

/// CodeRegion::near_in(base, rva900, size, span, ..) with ui_guard's reach test (the region's start within the
/// rel32 window of `base + lo`, its end within that of `base + hi`, 64 KiB short of either limit); the first
/// `refuse` acceptable candidates refused. The region (NULL when none), its size in `size_out`, and in `shown` how
/// many candidates the search offered.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_region_near(
    base: *mut u8,
    rva900: u32,
    size: usize,
    span: usize,
    lo: u32,
    hi: u32,
    refuse: u32,
    shown: *mut u32,
    size_out: *mut usize,
) -> *mut u8 {
    let (mut count, mut taken) = (0u32, 0u32);
    let base_at = base as usize;
    let found = CodeRegion::near_in(Address::new(base_at), rva900, size, span, |region| {
        count += 1;
        let start = region.start().value() as i64;
        let a = start - crate::image::b(base, lo) as i64;
        let b = start + size as i64 - crate::image::b(base, hi) as i64;
        let inside = |d: i64| d > i64::from(i32::MIN) + 0x10000 && d < i64::from(i32::MAX) - 0x10000;
        if !(inside(a) && inside(b)) {
            return false;
        }
        taken += 1;
        taken > refuse
    });
    ffi::put(shown, count);
    ffi::put(size_out, found.map_or(0, CodeRegion::size));
    found.map_or(core::ptr::null_mut(), CodeRegion::as_c)
}

/// CodeRegion::above(base, image_size, size): the region (NULL when none).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_region_above(base: *mut u8, image_size: usize, size: usize) -> *mut u8 {
    CodeRegion::above(Address::new(base as usize), image_size, size)
        .map_or(core::ptr::null_mut(), CodeRegion::as_c)
}

/// One CodeRegion::write session on `region` filled with `fill`: `op` 0 writes nothing and accepts; 1 writes
/// `bytes` at `offset`, then `jmp [rip+0]; dq target` behind them, then a trampoline of `bytes` back to `resume`
/// behind that; 2 refuses (body false); 3 writes `bytes` at `offset` (refused past the region). The session's
/// answer as 0/1; in `wrote` whether the body's writes were taken.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_region_write(
    region: *mut u8,
    fill: u8,
    op: c_int,
    offset: usize,
    bytes: *const u8,
    length: usize,
    target: *const c_void,
    resume: *const u8,
    wrote: *mut c_int,
) -> c_int {
    let Some(region) = CodeRegion::from_c(region) else {
        return -1;
    };
    let bytes = ffi::slice(bytes, length);
    let mut took = false;
    let answer = region.write(fill, |w| match op {
        0 => true,
        1 => {
            let Some(target) = Code::from_c(target) else {
                return false;
            };
            took = w.copy(offset, bytes)
                && w.jump(offset + bytes.len(), target)
                && w.trampoline(offset + bytes.len() + 14, bytes, Address::new(resume as usize));
            took
        }
        2 => false,
        _ => {
            took = w.copy(offset, bytes);
            took
        }
    });
    ffi::put(wrote, c_int::from(took));
    c_int::from(answer)
}

/// The region's checks: holds(offset, bytes) + 2 * holds_jump(jump_at, target) + 4 * (address_at(offset) is
/// `region + offset`).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_region_holds(
    region: *mut u8,
    offset: usize,
    bytes: *const u8,
    length: usize,
    jump_at: usize,
    target: *const c_void,
) -> c_int {
    let Some(region) = CodeRegion::from_c(region) else {
        return -1;
    };
    let holds = region.holds(offset, ffi::slice(bytes, length));
    let jump = Code::from_c(target).is_some_and(|code| region.holds_jump(jump_at, code));
    let at = region.address_at(offset) == Some(Address::new(region.as_c() as usize + offset));
    c_int::from(holds) + 2 * c_int::from(jump) + 4 * c_int::from(at)
}

/// ExportTable::of(base, size): 0 when refused; else 1 with the counts in `counts` [names, functions] and, for
/// every name i below `capacity`, in `entries[i]` its function-table entry (NULL when that name refuses the
/// table) and in `named[i]` whether it is `name`.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_exports(
    base: *mut u8,
    size: usize,
    name: *const c_char,
    counts: *mut u32,
    entries: *mut *mut u32,
    named: *mut c_int,
    capacity: usize,
) -> c_int {
    let Some(table) = ExportTable::of(Address::new(base as usize), size) else {
        return 0;
    };
    let counts = ffi::slice_mut(counts, 2);
    counts[0] = table.name_count();
    counts[1] = table.function_count();
    let entries = ffi::slice_mut(entries, capacity);
    let named = ffi::slice_mut(named, capacity);
    // SAFETY: the test's own 0-ended name (C's string literal).
    let name = unsafe { CStr::from_ptr(name) };
    for (i, (entry, is)) in entries.iter_mut().zip(named.iter_mut()).enumerate() {
        let i = i as u32;
        *entry = table.named_entry(i).map_or(core::ptr::null_mut(), ExportEntry::as_c);
        *is = c_int::from(table.name_is(i, name));
    }
    1
}

/// ExportEntry::from_c(entry).set(value) as 0/1 (-1 for NULL); in `before` (when not NULL) what get() read first.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_export_set(entry: *mut u32, value: u32, before: *mut u32) -> c_int {
    let Some(entry) = ExportEntry::from_c(entry) else {
        return -1;
    };
    if !before.is_null() {
        ffi::put(before, entry.get());
    }
    c_int::from(entry.set(value))
}

/// The C heap: `op` 0 = CBlock::<u64>::allocate(count) (each record set to its index); 1 = resize `block` to
/// `count` records (NULL when refused, and then `block` is still whole); 2 = free `block` (NULL); 3 =
/// CBlock::<c_char>::copy_text(text[..count]). The block; its room in `room`.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_c_block(
    op: c_int,
    block: *mut c_void,
    count: usize,
    text: *const u8,
    room: *mut usize,
) -> *mut c_void {
    let made = match op {
        0 => CBlock::<u64>::allocate(count).map(|b| {
            b.with_mut(|all| all.iter_mut().take(count).enumerate().for_each(|(i, r)| *r = i as u64));
            b.as_ptr().cast::<c_void>()
        }),
        1 => CBlock::<u64>::from_c(block.cast()).and_then(|b| b.resize(count)).map(|b| b.as_ptr().cast()),
        2 => {
            if let Some(b) = CBlock::<u64>::from_c(block.cast()) {
                b.free();
            }
            None
        }
        _ => CBlock::<c_char>::copy_text(ffi::slice(text, count)).map(|b| b.as_ptr().cast()),
    };
    let size = match op {
        3 => CBlock::<c_char>::from_c(made.unwrap_or(core::ptr::null_mut()).cast()).map_or(0, CBlock::room),
        _ => CBlock::<u64>::from_c(made.unwrap_or(core::ptr::null_mut()).cast()).map_or(0, CBlock::room),
    };
    ffi::put(room, size);
    made.unwrap_or(core::ptr::null_mut())
}

/// CBlock::<c_char>::from_c(text).with_text: the length C's strlen gives (-1 for NULL).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_c_text_length(text: *mut c_char) -> i64 {
    CBlock::<c_char>::from_c(text).map_or(-1, |b| b.with_text(|t| t.len() as i64))
}

/// Batch R5: os::module_handle(name[..length]) (NULL when not loaded; `terminated` 0 drops the terminating 0).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_module_handle(name: *const u16, length: usize, terminated: c_int) -> *mut c_void {
    let mut wide = [0u16; 64];
    let units = ffi::slice(name, length.min(63));
    wide[..units.len()].copy_from_slice(units);
    let end = if terminated != 0 { units.len() + 1 } else { units.len() };
    crate::os::module_handle(&wide[..end]).map_or(core::ptr::null_mut(), |a| a.value() as *mut c_void)
}

/// Batch R5: CodePage::<4096>::write_executable on `page`: `refuse` nonzero makes the body refuse; else a jump to
/// `target` at `offset`. The session's answer as 0/1.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_write_executable(
    page: *mut u8,
    offset: u32,
    target: *const c_void,
    refuse: c_int,
) -> c_int {
    let Some(page) = crate::patch::CodePage::<4096>::from_c(page) else {
        return -1;
    };
    c_int::from(
        page.write_executable(|w| refuse == 0 && Code::from_c(target).is_some_and(|t| w.jump(offset, t))),
    )
}

/// The words a test router reads (a module's state in miniature).
#[repr(C)]
pub struct RouteTest {
    /// The object routed to ours.
    controller: crate::AtomicU64,
    /// Calls routed to ours, per router.
    hits: [crate::AtomicI64; 2],
    /// Our targets, per router.
    ours: [crate::AtomicU64; 2],
    /// X4's targets, per router.
    original: [crate::AtomicU64; 2],
}

/// The test router's words.
static ROUTE_TEST: RouteTest = RouteTest {
    controller: crate::AtomicU64::new(0),
    hits: [crate::AtomicI64::new(0), crate::AtomicI64::new(0)],
    ours: [crate::AtomicU64::new(0), crate::AtomicU64::new(0)],
    original: [crate::AtomicU64::new(0), crate::AtomicU64::new(0)],
};

crate::vtable_router!(x4_test_router, ROUTE_TEST, RouteTest, controller: controller, hits: hits[1], ours: ours[1],
    original: original[1]);

/// Batch R5: aim the test router (its words at index 1) and answer its address.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_router_aim(
    controller: u64,
    ours: *const c_void,
    original: *const c_void,
) -> *const c_void {
    use crate::Ordering::SeqCst;
    ROUTE_TEST.controller.store(controller, SeqCst);
    ROUTE_TEST.ours[1].store(ours as u64, SeqCst);
    ROUTE_TEST.original[1].store(original as u64, SeqCst);
    Code::of(x4_test_router as unsafe extern "C" fn()).as_c()
}

/// Batch R5: the test router's counters: index 1 + 1000 * index 0 (index 0 must stay 0).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_router_hits() -> i64 {
    use crate::Ordering::SeqCst;
    ROUTE_TEST.hits[1].load(SeqCst) + 1000 * ROUTE_TEST.hits[0].load(SeqCst)
}

/// Batch R19 (texture_find's page, read back by test_xr_r19): on `region` (8 pages C allocated read-write), the
/// data part set as txf_page_write sets it (0x4000 bytes 0xff from 0x1000, counters at 0x5000 and 0x5008 = 0,
/// the way back at 0x5010 = `back`), then write_first over the first page (0x100 bytes int3, `mov eax, 0x19;
/// ret` at 0); out[0] the region's size after (whole: 8 pages), out[1] the word at 0x5010 read back; 1 when
/// every step answered true. Then write_code_checked swaps `code`'s first 5 bytes for `bytes` (answer in out[2]).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_r19(
    region: *mut u8,
    back: *mut u8,
    code: *mut u8,
    bytes: *const u8,
    out: *mut u64,
) -> c_int {
    let (Some(region), out) = (CodeRegion::from_c(region), ffi::slice_mut(out, 3)) else {
        return 0;
    };
    if out.len() != 3 {
        return 0;
    }
    let mut ok = region.fill(0x1000, 0x4000, 0xff);
    for (offset, value) in [(0x5000, 0), (0x5008, 0), (0x5010, back as u64)] {
        ok &= region.word(offset).inspect(|word| word.set(value)).is_some();
    }
    ok &= region.word(0x5004).is_none() && !region.fill(0x7ff0, 0x20, 0);
    ok &= region.write_first(0x1000, 0x100, 0xcc, |w| w.copy(0, &[0xb8, 0x19, 0, 0, 0, 0xc3]));
    out[0] = region.size() as u64;
    out[1] = region.word(0x5010).map_or(0, |word| word.get());
    let bytes = ffi::slice(bytes, 5);
    out[2] =
        u64::from(bytes.len() == 5 && crate::patch::write_code_checked(Address::new(code as usize), bytes));
    c_int::from(ok)
}

/// Batch R23: os::alloc(bytes) (read back against mem_count's counters by test_xr_r23); NULL when it failed.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_r23_pages(bytes: usize) -> *mut u8 {
    crate::os::alloc(bytes).map_or(core::ptr::null_mut(), |pages| pages.as_c())
}

/// Batch R23: os::release(pages): 1 when Windows released them.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_r23_release(pages: *mut u8) -> c_int {
    c_int::from(crate::os::release(pages))
}
