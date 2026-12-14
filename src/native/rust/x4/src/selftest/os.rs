//! Batch R3's Windows calls, read back by test_x4_rust.c (x4/tests/test_x4_rust_os.h) against C's own calls:
//! thread::wait_any, os::cpu_has_cmpxchg16b, the process heap, reserve + commit, run-time-sized pages,
//! utf8_to_utf16, File, the BCrypt SHA-256 stream, Lua::push_status_text.
use core::ffi::{c_int, c_void};

use crate::Address;
use crate::crypto::Sha256Algorithm;
use crate::ffi;
use crate::lua::Lua;
use crate::thread::{self, Handle};

/// thread::wait_any over `count` handles (HANDLE array) for `milliseconds`.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_wait_any(handles: *const *mut c_void, count: usize, milliseconds: u32) -> u32 {
    let raw = ffi::slice(handles, count.min(64));
    let Some(first) = raw.first().and_then(|&h| Handle::from_raw(h)) else {
        return thread::wait_any(&[], milliseconds);
    };
    let mut own = [first; 64];
    for (slot, &h) in own.iter_mut().zip(raw) {
        match Handle::from_raw(h) {
            Some(handle) => *slot = handle,
            None => return thread::WAIT_FAILED,
        }
    }
    thread::wait_any(&own[..raw.len()], milliseconds)
}

/// os::cpu_has_cmpxchg16b as 0/1.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_cmpxchg16b() -> c_int {
    c_int::from(crate::os::cpu_has_cmpxchg16b())
}

/// The process heap: a block of `bytes` from heap_alloc (NULL when refused) the test writes and gives back by
/// x4_test_heap_free.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_heap_alloc(bytes: usize) -> *mut u8 {
    crate::os::heap_alloc(bytes).map_or(core::ptr::null_mut(), |a| a.value() as *mut u8)
}

/// os::heap_free as 0/1.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_heap_free(block: *mut u8) -> c_int {
    c_int::from(crate::os::heap_free(Address::new(block as usize)))
}

/// os::reserve(at, bytes) then, when `commit` is nonzero, os::commit(region + offset, commit): the region (NULL
/// when the reservation or the commit failed).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_reserve(at: usize, bytes: usize, offset: usize, commit: usize) -> *mut u8 {
    let Some(region) = crate::os::reserve(Address::new(at), bytes) else {
        return core::ptr::null_mut();
    };
    if commit != 0 && !crate::os::commit(region.offset(offset), commit) {
        return core::ptr::null_mut();
    }
    region.value() as *mut u8
}

/// os::alloc(bytes) (NULL when refused); the test frees it with VirtualFree.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_alloc(bytes: usize) -> *mut u8 {
    crate::os::alloc(bytes).map_or(core::ptr::null_mut(), |a| a.value() as *mut u8)
}

/// os::utf8_to_utf16(text[..length], wide[..capacity]): the units written with the 0, or 0 when refused.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_utf16(text: *const u8, length: usize, wide: *mut u16, capacity: usize) -> c_int {
    let text = ffi::slice(text, length);
    let wide = ffi::slice_mut(wide, capacity);
    crate::os::utf8_to_utf16(text, wide).map_or(0, |n| n as c_int)
}

/// File::create(path) then one write per part (`parts` lengths over `data`): 1 when every call succeeded.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_file(
    path: *const u16,
    units: usize,
    data: *const u8,
    parts: *const usize,
    n: usize,
) -> c_int {
    let Some(mut file) = crate::os::File::create(ffi::slice(path, units)) else {
        return 0;
    };
    let mut at = data;
    for &part in ffi::slice(parts, n) {
        if !file.write(ffi::slice(at, part)) {
            return 0;
        }
        at = at.wrapping_add(part);
    }
    1
}

/// SHA-256 by crypto::Sha256Algorithm / Sha256Hash: the data fed in two parts (split at `split`), finished into
/// out[0..32], then the same hash object reused for the whole data at once into out[32..64]. 1 when every call
/// succeeded.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_sha256(data: *const u8, length: usize, split: usize, out: *mut u8) -> c_int {
    let data = ffi::slice(data, length);
    let out = ffi::slice_mut(out, 64);
    let (Some(algorithm), true) = (Sha256Algorithm::open(), out.len() == 64) else {
        return 0;
    };
    let Some(hash) = algorithm.create_hash() else {
        algorithm.close();
        return 0;
    };
    let split = split.min(data.len());
    let (mut first, mut second) = ([0u8; 32], [0u8; 32]);
    let ok = hash.update(&data[..split])
        && hash.update(&data[split..])
        && hash.finish(&mut first)
        && hash.update(data)
        && hash.finish(&mut second);
    out[..32].copy_from_slice(&first);
    out[32..].copy_from_slice(&second);
    let closed = hash.destroy() & algorithm.close();
    c_int::from(ok && closed)
}

/// Lua::push_status_text: a status row "lua_test_text" with `text[..length]` (none when length is 0), built in a
/// `capacity`-byte buffer. Answers 1.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_lua_text(
    state: *mut c_void,
    capacity: usize,
    text: *const u8,
    length: usize,
) -> c_int {
    let mut lua = Lua::from_c(state);
    let text = ffi::slice(text, length);
    let mut out = [0u8; 256];
    let capacity = capacity.min(out.len());
    lua.push_status_text(c"lua_test_text", &mut out[..capacity], |row| {
        if !text.is_empty() {
            row.chars("text", text);
        }
        row.end()
    });
    1
}

/// step_watch's walk of another thread in Rust: thread::open(id), suspend, CONTROL | INTEGER registers, resume,
/// then Context::frames stepped with the table looked up at `pc - 1` above the first frame, within [lo, hi]. The
/// frames' Rip in `pcs`; their count (0 when the thread could not be read).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_walk_thread(id: u32, lo: u64, hi: u64, pcs: *mut u64, capacity: usize) -> usize {
    let pcs = ffi::slice_mut(pcs, capacity);
    let Some(handle) = thread::open(id, thread::OPEN_SUSPEND_RESUME | thread::OPEN_GET_CONTEXT) else {
        return 0;
    };
    if handle.suspend() == u32::MAX {
        handle.close();
        return 0;
    }
    let context = handle.context(thread::CONTROL | thread::INTEGER);
    handle.resume();
    handle.close();
    let Some(context) = context else {
        return 0;
    };
    let mut walk = context.frames();
    let mut n = 0;
    while n < pcs.len() && walk.rip() != 0 {
        let pc = walk.rip();
        pcs[n] = pc;
        n += 1;
        if lo == 0 || walk.rsp() < lo || walk.rsp() + 8 > hi {
            break;
        }
        if !walk.step_at(if n > 1 { pc - 1 } else { pc }) {
            break;
        }
        if walk.rip() != 0 && (walk.rsp() < lo || walk.rsp() > hi) {
            break;
        }
    }
    n
}

/// own::RunTable::<u64>::allocate(count): record count - 1 set to 0xabc, the room in `room`; the table (NULL when
/// refused), which the test frees with VirtualFree.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_run_table(count: usize, room: *mut usize) -> *mut u64 {
    let Some(table) = crate::RunTable::<u64>::allocate(count) else {
        return core::ptr::null_mut();
    };
    ffi::put(room, table.room());
    if count > 0 {
        table.set_at(count - 1, 0xabc);
    }
    table.as_ptr()
}

/// own::RunTable's noted rooms into out[0..5]: the bytes allocate(1000) noted for a u64 table (0 = not listed), its
/// room asked of Windows (records), record 1023 read back after set_at, the noted bytes after release (0 =
/// forgotten), the bytes noted for a u32 table of 3 records.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_run_rooms(out: *mut u64) {
    let out = ffi::slice_mut(out, 5);
    let Some(table) = crate::RunTable::<u64>::allocate(1000).filter(|_| out.len() == 5) else {
        return;
    };
    let base = Address::new(table.as_ptr() as usize);
    out[0] = crate::own::rooms_find(base).unwrap_or(0) as u64;
    out[1] = table.room() as u64;
    table.set_at(1023, 0x5eed);
    out[2] = table.at(1023);
    table.release();
    out[3] = crate::own::rooms_find(base).unwrap_or(0) as u64;
    if let Some(small) = crate::RunTable::<u32>::allocate(3) {
        out[4] = crate::own::rooms_find(Address::new(small.as_ptr() as usize)).unwrap_or(0) as u64;
        small.release();
    }
}

/// world_hash's four root handles as one state field (C's `BCRYPT_HASH_HANDLE world_sha_roots[4]`).
static TEST_SHA_ROOTS: crate::Cell<[Option<crate::crypto::Sha256Hash>; 4]> = crate::Cell::new([None; 4]);

/// The state field above as C sees it (its CField pointer): roots[2] a fresh reusable hash, the others NULL; the
/// provider into `algorithm` (the test hashes with roots[2], then destroys it and closes the provider).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_sha_roots(algorithm: *mut *mut c_void) -> *mut [*mut c_void; 4] {
    use crate::c::CField;
    let provider = Sha256Algorithm::open();
    let mut roots = [None; 4];
    roots[2] = provider.and_then(Sha256Algorithm::create_hash);
    TEST_SHA_ROOTS.set(roots);
    ffi::put(algorithm.cast::<Option<Sha256Algorithm>>(), provider);
    TEST_SHA_ROOTS.c_pointer()
}

/// step_watch's process figures by x4::os, into out[0..16]: process_memory (faults, peak, working set, pagefile),
/// memory_status (available, load), io_counters (read bytes, reads), process_times (kernel, user), this thread's
/// times (kernel + user), utc_now (year, month), the module count and the first module's base. The answer's bits:
/// which calls succeeded (1 memory, 2 status, 4 io, 8 times, 16 thread times, 32 utc, 64 modules).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_figures(thread: *mut c_void, out: *mut u64, name: *mut u8, capacity: usize) -> u32 {
    use crate::os;
    let out = ffi::slice_mut(out, 16);
    let mut bits = 0u32;
    if let (Some(m), true) = (os::process_memory(), out.len() == 16) {
        (out[0], out[1], out[2], out[3]) =
            (u64::from(m.faults), m.peak_working_set, m.working_set, m.pagefile);
        bits |= 1;
    }
    if let Some(s) = os::memory_status() {
        (out[4], out[5]) = (s.available_physical, u64::from(s.load));
        bits |= 2;
    }
    if let Some(io) = os::io_counters() {
        (out[6], out[7]) = (io.read_bytes, io.reads);
        bits |= 4;
    }
    if let Some((kernel, user)) = os::process_times() {
        (out[8], out[9]) = (kernel, user);
        bits |= 8;
    }
    if let Some((kernel, user)) = Handle::from_raw(thread).and_then(Handle::times) {
        out[10] = kernel + user;
        bits |= 16;
    }
    if let Some(t) = os::utc_now() {
        (out[11], out[12]) = (u64::from(t.year), u64::from(t.month));
        bits |= 32;
    }
    let mut modules = [Address::new(0); 256];
    if let Some(n) = os::process_modules(&mut modules) {
        (out[13], out[14]) = (n as u64, modules[0].value() as u64);
        out[15] = os::module_base_name(modules[0], ffi::slice_mut(name, capacity)) as u64;
        bits |= 64;
    }
    bits
}

/// os::nt_query_thread(function, thread, class, buffer[..length]): the status, the bytes in `got`.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_nt_thread(
    function: *const c_void,
    thread: *mut c_void,
    class: u32,
    buffer: *mut u8,
    length: usize,
    got: *mut u32,
) -> i32 {
    let Some(handle) = Handle::from_raw(thread) else {
        return -2;
    };
    let (status, n) = crate::os::nt_query_thread(
        Address::new(function as usize),
        handle,
        class,
        ffi::slice_mut(buffer, length),
    );
    ffi::put(got, n);
    status
}

/// os::nt_query_system(function, class, buffer[..length]): the status, the bytes wanted in `need`.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_nt_system(
    function: *const c_void,
    class: u32,
    buffer: *mut u8,
    length: usize,
    need: *mut u32,
) -> i32 {
    let (status, n) =
        crate::os::nt_query_system(Address::new(function as usize), class, ffi::slice_mut(buffer, length));
    ffi::put(need, n);
    status
}

/// os::unicode_string_in(buffer[..length], out[..capacity]): the units copied, -1 when refused.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_unicode_in(
    buffer: *const u8,
    length: usize,
    out: *mut u16,
    capacity: usize,
) -> i64 {
    crate::os::unicode_string_in(ffi::slice(buffer, length), ffi::slice_mut(out, capacity))
        .map_or(-1, |n| n as i64)
}

/// Batch R16's raised code (the vectored handler continues it).
const R16_CODE: u32 = 0xe016_1616;
/// What the R16 handlers saw: bit 1 the raise reached the vectored handler, bit 2 the filter got the caller's
/// address with a step up.
static R16_SEEN: crate::AtomicU32 = crate::AtomicU32::new(0);

/// The R16 filter: the exception at hand is the caller's own (address = Rip) and its walk steps up.
fn r16_filter(info: Option<&crate::guard::ExceptionInfo>) -> i32 {
    if let Some(info) = info.filter(|info| info.address().value() as u64 == info.rip()) {
        let mut walk = info.frames();
        if walk.step() && walk.rip() != info.rip() {
            R16_SEEN.fetch_or(2, crate::Ordering::AcqRel);
        }
    }
    0
}
crate::exception_handler!(fn r16_filter_entry = r16_filter);

/// The R16 vectored handler: our raised code is noted and continued, anything else searched on.
fn r16_vectored(info: Option<&crate::guard::ExceptionInfo>) -> i32 {
    match info {
        Some(info) if info.has_record() && info.code() == R16_CODE => {
            R16_SEEN.fetch_or(1, crate::Ordering::AcqRel);
            -1
        }
        _ => 0,
    }
}
crate::exception_handler!(fn r16_vectored_entry = r16_vectored);

/// Batch R16 (crash_note's calls): out[0] the module base of `at` (os::module_of; 0 = None), out[1] the length of
/// its file name in `name` (module_file_name), out[2] os::exit_code (u64::MAX = None); `path` gets "ab" and "cd"
/// by two open_append files. The answer's bits: 1 our filter read back as set, 2 the vectored handler continued a
/// raise, 4 with_exception_here reached our filter through Handler::call.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_r16(
    at: *const c_void,
    name: *mut u16,
    capacity: usize,
    path: *const u16,
    units: usize,
    out: *mut u64,
) -> u32 {
    use crate::guard::{self, Handler};
    let out = ffi::slice_mut(out, 3);
    if out.len() != 3 {
        return 0;
    }
    out[0] = crate::os::module_of(Address::new(at as usize)).map_or(0, |m| m.value() as u64);
    out[1] =
        crate::os::module_file_name(Address::new(out[0] as usize), ffi::slice_mut(name, capacity)) as u64;
    out[2] = crate::os::exit_code().map_or(u64::MAX, u64::from);
    for text in [b"ab", b"cd"] {
        if let Some(mut file) = crate::os::File::open_append(ffi::slice(path, units)) {
            let _ = file.write_some(text);
            let _ = file.flush();
        }
    }
    let ours = Handler::new(r16_filter_entry);
    let before = guard::set_unhandled_filter(Some(ours));
    let mut bits = u32::from(guard::set_unhandled_filter(before) == Some(ours));
    if guard::add_vectored(true, Handler::new(r16_vectored_entry)).is_some() {
        guard::raise(R16_CODE);
    }
    guard::with_exception_here(|info| ours.call(Some(info)));
    let seen = R16_SEEN.load(crate::Ordering::Acquire);
    bits |= ((seen & 1) << 1) | ((seen & 2) << 1);
    bits
}

/// Batch R22 (core/tick, core/timer_resolution): out[0] a timer made, out[1] set 100 us ahead, out[2] its
/// wait, out[3] the process pseudo-handle, out[4] load_library(`dll`), out[5] export_of(that, `name`), out[6]
/// switch_to_thread (after yield_processor).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_r22(dll: *const u16, units: usize, name: *const core::ffi::c_char, out: *mut u64) {
    use crate::thread;
    let out = ffi::slice_mut(out, 7);
    if out.len() != 7 || name.is_null() {
        return;
    }
    let timer = thread::waitable_timer_create(true).or_else(|| thread::waitable_timer_create(false));
    if let Some(timer) = timer {
        out[0] = 1;
        out[1] = u64::from(timer.set_timer_relative(-1000));
        out[2] = u64::from(timer.wait(1000));
        timer.close();
    }
    out[3] = crate::os::current_process().raw() as u64;
    let module = crate::os::load_library(ffi::slice(dll, units));
    out[4] = module.map_or(0, |m| m.value() as u64);
    // SAFETY: the C test passes a NUL-terminated name.
    let name = unsafe { core::ffi::CStr::from_ptr(name) };
    out[5] = module.and_then(|m| crate::os::export_of(m, name)).map_or(0, |f| f.value() as u64);
    thread::yield_processor();
    out[6] = u64::from(thread::switch_to_thread());
}

/// Batch R25 (core/cpu_home): out[0] process_id, out[1] tick_count, out[2] tick_count64, out[3] the wait(0)
/// of this process opened to wait on, out[4] 1 when pid 0 opens (it must not), out[5] the processor groups,
/// out[6] / out[7] the process / system affinity masks, out[8] the bytes RelationAll needs, out[9] the bytes
/// written into `info` (0 when refused), out[10] the ideal processor before 0 was set, out[11] the answer of
/// setting it back, out[12] the mapping's view (0x2525 written at its start; the mapping stays open: the C
/// test opens the same name and reads it, then closes `out[13]`, the mapping's handle).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_r25(
    name: *const u16,
    units: usize,
    info: *mut u8,
    info_bytes: usize,
    out: *mut u64,
) {
    use crate::{os, thread};
    let out = ffi::slice_mut(out, 14);
    if out.len() != 14 {
        return;
    }
    out[0] = u64::from(os::process_id());
    out[1] = u64::from(os::tick_count());
    out[2] = os::tick_count64();
    if let Some(process) = os::open_process_to_wait(os::process_id()) {
        out[3] = u64::from(process.wait(0));
        process.close();
    }
    out[4] = u64::from(os::open_process_to_wait(0).is_some_and(thread::Handle::close));
    out[5] = u64::from(os::active_processor_groups());
    if let Some((process, system)) = os::process_affinity_mask(os::current_process()) {
        (out[6], out[7]) = (process as u64, system as u64);
    }
    let mut size = 0u32;
    os::logical_processor_information(os::RELATION_ALL, None, &mut size);
    out[8] = u64::from(size);
    let buffer = ffi::slice_mut(info, info_bytes);
    if os::logical_processor_information(os::RELATION_ALL, Some(buffer), &mut size) {
        out[9] = u64::from(size);
    }
    if let Some(me) = thread::open(os::thread_id(), thread::OPEN_SET_INFORMATION | thread::OPEN_QUERY) {
        let was = me.set_ideal_processor(0);
        out[10] = u64::from(was);
        out[11] = u64::from(me.set_ideal_processor(if was == u32::MAX { 0 } else { was }));
        me.close();
    }
    if let Some(mapping) = os::file_mapping_create(64, ffi::slice(name, units)) {
        if let Some(view) = os::map_view(mapping, 64) {
            // SAFETY: a fresh 64-byte view of ours.
            unsafe { view.as_c().cast::<u32>().write(0x2525) };
            out[12] = view.value() as u64;
        }
        out[13] = mapping.raw() as u64;
    }
}

/// Batch R26 (session/periodic_save's paths): `case` 0 = "%lsmpsave" of `wide`, 1 = "%ls\\%hs.xml" of `wide`
/// and `ansi`, 2 = "%ls\\s%llu.%ls" of `wide`, `number`, `wide`, 3 = "\\\\.\\%c:" of `wide`'s first unit,
/// 4 = "%hs" of `ansi`;
/// into `out` of `units` units (x4::os::WideFormat); the answer as the CRT's _snwprintf.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_r26(
    case: c_int,
    wide: *const u16,
    ansi: *const u8,
    number: u64,
    out: *mut u16,
    units: usize,
) -> c_int {
    let wide = ffi::slice(wide, 64);
    let ansi = ffi::slice(ansi, 64);
    let mut format = crate::os::WideFormat::new(ffi::slice_mut(out, units));
    match case {
        0 => format.wide(wide).text("mpsave"),
        1 => format.wide(wide).text("\\").ansi(ansi).text(".xml"),
        2 => format.wide(wide).text("\\s").unsigned(number).text(".").wide(wide),
        3 => format.text("\\\\.\\").unit(wide.first().copied().unwrap_or(0)).text(":"),
        _ => format.ansi(ansi),
    };
    format.finish()
}
