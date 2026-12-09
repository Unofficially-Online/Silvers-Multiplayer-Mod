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
