//! Verify X4: the running build by its PE timestamp and image size (at the DLL's load, and in full at the
//! start), the executable on disk by its size and SHA-256, and the frame call's and FrameTick's pins. Any
//! other executable is refused; an unknown one stays on the 9.00 row, whose pins refuse every feature.
use core::ffi::CStr;

use x4::Address;
use x4::CText;
use x4::crypto::Sha256Algorithm;
use x4::os::File;

use super::c_api;
use super::digest_compute::hex32;
use super::pins_check::hash_ok;
use super::types::{CALL_PIN_RVA, CALL_PIN_SHA, TICK_PIN_SHA, TICK_RVA};

/// IMAGE_DOS_SIGNATURE ("MZ").
const DOS_SIGNATURE: u16 = 0x5a4d;
/// IMAGE_NT_SIGNATURE ("PE\0\0").
const NT_SIGNATURE: u32 = 0x4550;
/// IMAGE_FILE_MACHINE_AMD64.
const MACHINE_AMD64: u16 = 0x8664;
/// The farthest e_lfanew the gate accepts.
const LFANEW_MAX: i32 = 4096;

/// The fields of the PE headers the gate compares (IMAGE_NT_HEADERS64's TimeDateStamp and SizeOfImage).
struct Headers {
    /// FileHeader.TimeDateStamp.
    timestamp: u32,
    /// OptionalHeader.SizeOfImage.
    image_size: u32,
}

/// The headers of the image at `base` when it is an AMD64 PE (C's e_magic / e_lfanew / Signature / Machine
/// checks, read in place as C does).
fn headers(base: Address) -> Option<Headers> {
    if base.load_plain::<u16>() != DOS_SIGNATURE {
        return None;
    }
    let lfanew = base.offset(0x3c).load_plain::<i32>();
    if !(0..=LFANEW_MAX).contains(&lfanew) {
        return None;
    }
    let nt = base.offset(lfanew as usize);
    if nt.load_plain::<u32>() != NT_SIGNATURE || nt.offset(4).load_plain::<u16>() != MACHINE_AMD64 {
        return None;
    }
    Some(Headers { timestamp: nt.offset(8).load_plain(), image_size: nt.offset(0x50).load_plain() })
}

/// C's file_ok: the executable on disk has the running build's size and SHA-256.
pub fn file_ok() -> bool {
    let mut path = [0u16; 32768];
    let n = c_api::module_path(&mut path);
    if n == 0 || n >= path.len() {
        return false;
    }
    let Some(mut file) = File::open_read(&path[..=n], false) else {
        return false;
    };
    let build = c_api::build();
    if file.size().is_none_or(|size| size as u64 != c_api::build_size(build)) {
        return false;
    }
    let Some(algorithm) = Sha256Algorithm::open() else {
        return false;
    };
    let ok = algorithm.create_hash_once().is_some_and(|hash| {
        let mut buffer = [0u8; 65536];
        let mut raw = [0u8; 32];
        let streamed = loop {
            match file.read_some(&mut buffer) {
                None => break false,
                Some(0) => break true,
                Some(got) if !hash.update(&buffer[..got as usize]) => break false,
                Some(_) => {}
            }
        };
        let expected = c_api::text(c_api::build_sha(build));
        let ok = streamed && hash.finish(&mut raw) && Some(&hex32(&raw)[..64]) == expected;
        hash.destroy();
        ok
    });
    algorithm.close();
    ok
}

/// C's x4_select_running (at the DLL's load): the build row whose PE timestamp and image size the running
/// executable has (the last such row); left as it was when none has.
pub fn select_running() {
    let Some(running) = c_api::running_image() else {
        return;
    };
    let Some(headers) = headers(running) else {
        return;
    };
    for i in 0..c_api::build_count() {
        let image_size = c_api::build_image_size(i);
        if headers.timestamp == c_api::build_timestamp(i) && headers.image_size == image_size {
            c_api::x4_build.set(i);
        }
    }
}

/// C's verify (at the start): the image, the build by PE timestamp, image size, file size and SHA-256 (the
/// 9.00 row again when the file differs), then the frame call's and FrameTick's pins.
pub fn verify() -> bool {
    let image = c_api::running_image().unwrap_or(Address::NULL);
    c_api::image.set(image);
    let Some(headers) = (!image.is_null()).then(|| headers(image)).flatten() else {
        return false;
    };
    let count = c_api::build_count();
    let which = (0..count).rfind(|&i| headers.timestamp == c_api::build_timestamp(i)).unwrap_or(count);
    if which == count || headers.image_size != c_api::build_image_size(which) {
        return false;
    }
    c_api::x4_build.set(which);
    if !file_ok() {
        c_api::x4_build.set(0);
        return false;
    }
    pin(CALL_PIN_RVA, 24, CALL_PIN_SHA) && pin(TICK_RVA, 32, TICK_PIN_SHA)
}

/// hash_ok(X4P(rva900), length, sha): a pin of the frame call in place.
fn pin(rva900: u32, length: u32, sha: &'static CStr) -> bool {
    hash_ok(x4::image::address(rva900), length, CText::of(sha))
}
