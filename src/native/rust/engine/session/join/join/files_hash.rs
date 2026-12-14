//! A save file's SHA-256 on the thread that made the save: BCrypt's when its provider opens, the portable one
//! (core/sha256.h) otherwise; the portable routine held the step longer on a raw save than the compression it saves.
use x4::crt::CBlock;
use x4::crypto::Sha256Algorithm;
use x4::os::File;

use super::c_api::PortableSha;

/// The read's chunk (C's 4u << 20).
const CHUNK: usize = 4 << 20;

/// C's join_file_sha: the SHA-256 of the file at `path` (0-terminated) into `sha` and its length into `bytes`
/// (counted as read); false when it cannot be opened, the heap refuses the buffer, a read or a hash step fails.
pub fn file_sha(path: &[u16], sha: &mut [u8; 32], bytes: &mut u64) -> bool {
    let Some(mut file) = File::open_read(path, true) else {
        return false;
    };
    let algorithm = Sha256Algorithm::open();
    let hash = algorithm.and_then(Sha256Algorithm::create_hash_once);
    let mut portable = PortableSha::start();
    let buffer = CBlock::<u8>::allocate(CHUNK);
    let mut ok = buffer.is_some();
    *bytes = 0;
    while ok {
        let Some(block) = buffer else {
            break;
        };
        let Some(got) = block.with_mut(|all| file.read_some(&mut all[..CHUNK])) else {
            ok = false;
            break;
        };
        if got == 0 {
            break;
        }
        let got = got as usize;
        block.with(|all| match hash {
            Some(stream) => ok = stream.update(&all[..got]),
            None => portable.update(&all[..got]),
        });
        *bytes = bytes.wrapping_add(got as u64);
    }
    if let Some(block) = buffer {
        block.free();
    }
    drop(file);
    if ok {
        ok = match hash {
            Some(stream) => stream.finish(sha),
            None => {
                portable.finish(sha);
                true
            }
        };
    }
    if let Some(stream) = hash {
        stream.destroy();
    }
    if let Some(provider) = algorithm {
        provider.close();
    }
    ok
}
