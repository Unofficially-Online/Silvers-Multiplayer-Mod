//! Batch R8's file calls, read back by test_x4_rust.c (x4/tests/test_x4_rust_os.h) against C's own calls: the
//! join's file write (a private temporary file in pieces, flushed, moved over the target), its whole-file read
//! and its streamed SHA-256 (a one-stream BCrypt hash), each written here with os::File as a module would; batch
//! R9's folder, delete, seek, current-thread priority and private-bytes calls; batch R10's write into memory and
//! periodic_save's volume calls.
use core::ffi::c_int;

use crate::crypto::Sha256Algorithm;
use crate::ffi;
use crate::os::{self, File};

/// The longest path (with its 0) the test's write takes, the temporary name included.
const PATH_MAX: usize = 268;

/// C's join_file_write with os::File: `path` + ".tmp" made privately, `data` written in pieces of at most
/// `piece` bytes, flushed, closed, then moved over `path`. 1 when every call succeeded.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_file_write(
    path: *const u16,
    units: usize,
    data: *const u8,
    size: usize,
    piece: usize,
) -> c_int {
    let path = ffi::slice(path, units);
    let data = ffi::slice(data, size);
    let Some(length) = path.iter().position(|&u| u == 0) else {
        return 0;
    };
    let mut temp = [0u16; PATH_MAX];
    if length + 5 > temp.len() || piece == 0 {
        return 0;
    }
    temp[..length].copy_from_slice(&path[..length]);
    for (slot, &unit) in temp[length..length + 4].iter_mut().zip(b".tmp") {
        *slot = u16::from(unit);
    }
    let Some(mut file) = File::create_private(&temp) else {
        return 0;
    };
    let mut at = 0;
    let mut ok = true;
    while ok && at < data.len() {
        let end = data.len().min(at + piece);
        match file.write_some(&data[at..end]) {
            Some(put) if put > 0 => at += put as usize,
            _ => ok = false,
        }
    }
    ok = file.flush() && ok;
    drop(file);
    c_int::from(ok && os::move_file_replacing(&temp, path))
}

/// C's join_file_read with os::File: the whole file (size above 0, at most 2 GiB) read into out[..capacity];
/// the size read, or -1 when a call failed, the size was refused or `out` is too small.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_file_read(path: *const u16, units: usize, out: *mut u8, capacity: usize) -> i64 {
    let Some(mut file) = File::open_read(ffi::slice(path, units), false) else {
        return -1;
    };
    let size = match file.size() {
        Some(size) if size > 0 && size <= 1 << 31 => size as usize,
        _ => return -1,
    };
    let out = ffi::slice_mut(out, capacity);
    if size > out.len() {
        return -1;
    }
    let mut at = 0;
    while at < size {
        match file.read_some(&mut out[at..size]) {
            Some(got) if got > 0 => at += got as usize,
            _ => return -1,
        }
    }
    at as i64
}

/// C's join_file_sha with os::File (sequential scan) and a one-stream BCrypt hash, read in `chunk`-byte pieces
/// (at most 4096): the digest into sha[..32] and the bytes read into *bytes; 1 when every call succeeded.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_file_sha(
    path: *const u16,
    units: usize,
    chunk: usize,
    sha: *mut u8,
    bytes: *mut u64,
) -> c_int {
    let Some(mut file) = File::open_read(ffi::slice(path, units), true) else {
        return 0;
    };
    let Some(algorithm) = Sha256Algorithm::open() else {
        return 0;
    };
    let Some(hash) = algorithm.create_hash_once() else {
        algorithm.close();
        return 0;
    };
    let mut buffer = [0u8; 4096];
    let chunk = chunk.clamp(1, buffer.len());
    let mut total = 0u64;
    let mut ok = true;
    while ok {
        match file.read_some(&mut buffer[..chunk]) {
            Some(0) => break,
            Some(got) => {
                ok = hash.update(&buffer[..got as usize]);
                total += u64::from(got);
            }
            None => ok = false,
        }
    }
    drop(file);
    let mut digest = [0u8; 32];
    ok = ok && hash.finish(&mut digest);
    ffi::slice_mut(sha, 32).copy_from_slice(&digest);
    ffi::slice_mut(bytes, 1)[0] = total;
    let closed = hash.destroy() & algorithm.close();
    c_int::from(ok && closed)
}

/// Batch R9's calls for the join's writer and saver, each step's answer as one bit: create_directory twice (made,
/// then "already there"), file_attributes of the folder (a directory), a private file written, opened, seek(4) and
/// three bytes read, delete_file, file_attributes of the deleted file (none), delete_file again (refused), the
/// calling thread set to the lowest priority through thread::current (the C test reads it back).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_files_r9(dir: *const u16, dir_units: usize, path: *const u16, units: usize) -> u32 {
    let dir = ffi::slice(dir, dir_units);
    let path = ffi::slice(path, units);
    let mut bits = 0u32;
    let mut step = |n: u32, ok: bool| bits |= u32::from(ok) << n;
    step(0, os::create_directory(dir));
    step(1, os::create_directory(dir));
    step(2, os::file_attributes(dir).is_some_and(|a| a & 0x10 != 0));
    let written = File::create_private(path).is_some_and(|mut f| f.write(b"0123456789") && f.flush());
    step(3, written);
    let mut three = [0u8; 3];
    let read = File::open_read(path, false)
        .is_some_and(|mut f| f.seek(4) && f.read_some(&mut three) == Some(3) && &three == b"456");
    step(4, read);
    step(5, os::delete_file(path));
    step(6, os::file_attributes(path).is_none());
    step(7, !os::delete_file(path));
    step(8, crate::thread::current().set_priority(crate::thread::PRIORITY_LOWEST));
    bits
}

/// os::process_memory_ex into out[0..3]: working set, peak working set, private bytes; 1 when the call worked.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_memory_ex(out: *mut u64) -> c_int {
    let out = ffi::slice_mut(out, 3);
    let Some(m) = os::process_memory_ex() else {
        return 0;
    };
    out.copy_from_slice(&[m.working_set, m.peak_working_set, m.private_usage]);
    1
}

/// Batch R10: Address::write_bytes of `length` bytes from `source` at `dest` (the C test compares the answer and the
/// bytes with its own WriteProcessMemory on a writable, a code, a read-only and a reserved page, and NULL).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_write_bytes(dest: *mut u8, source: *const u8, length: usize) -> c_int {
    let bytes = ffi::slice(source, length);
    c_int::from(crate::Address::new(dest as usize).write_bytes(bytes))
}

/// Batch R10: Address::write of one u32 (the typed form) at `dest`.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_write_u32(dest: *mut u8, value: u32) -> c_int {
    c_int::from(crate::Address::new(dest as usize).write(value))
}

/// Batch R10, periodic_save's volume calls on `path`: the volume root into root[0..capacity] (bit 0), the caller's
/// free bytes into *free (bit 1), the seek penalty of `device` into *penalty (bit 2; 1 = incurs one).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_volume(
    path: *const u16,
    units: usize,
    root: *mut u16,
    capacity: usize,
    device: *const u16,
    device_units: usize,
    free: *mut u64,
    penalty: *mut c_int,
) -> u32 {
    let path = ffi::slice(path, units);
    let root = ffi::slice_mut(root, capacity);
    let device = ffi::slice(device, device_units);
    let free = ffi::slice_mut(free, 1);
    let penalty = ffi::slice_mut(penalty, 1);
    let mut bits = u32::from(os::volume_path(path, root));
    if let Some(bytes) = os::disk_free_for_caller(path) {
        free[0] = bytes;
        bits |= 2;
    }
    if let Some(incurs) = os::drive_seek_penalty(device) {
        penalty[0] = c_int::from(incurs);
        bits |= 4;
    }
    bits
}
