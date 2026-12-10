//! Batch R8's file calls, read back by test_x4_rust.c (x4/tests/test_x4_rust_os.h) against C's own calls: the
//! join's file write (a private temporary file in pieces, flushed, moved over the target), its whole-file read
//! and its streamed SHA-256 (a one-stream BCrypt hash), each written here with os::File as a module would.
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
