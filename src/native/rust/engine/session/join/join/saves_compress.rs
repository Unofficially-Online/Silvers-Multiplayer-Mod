//! The raw join save (.xml) gzipped to .xml.gz, the file the joiner fetches, and the raw file removed: the SHA-256
//! and size of the .xml.gz. Half the processors, 2 to 8 threads (session/join/deflate.h).
use super::c_api::{self, PortableSha};
use super::{files_read, files_write, raws_delete};

/// The fewest deflate threads (C's 2u).
const THREADS_MIN: u32 = 2;

/// The most deflate threads (C's 8u).
const THREADS_MAX: u32 = 8;

/// C's join_save_gzip: `raw` read whole and gzipped, the gzip's SHA-256 into `sha` and size into `bytes`, written to
/// `gz`, then the raw file deleted on a thread of its own; false when the read, the gzip or the write failed.
pub fn save_gzip(raw: &[u16], gz: &[u16], sha: &mut [u8; 32], bytes: &mut u64) -> bool {
    let threads = (x4::os::processors() / 2).clamp(THREADS_MIN, THREADS_MAX);
    let Some((data, size)) = files_read::file_read(raw) else {
        return false;
    };
    let packed = data.with(|all| c_api::gzip(&all[..size], threads));
    data.free();
    if !packed.done {
        if let Some(block) = packed.data {
            block.free();
        }
        return false;
    }
    let mut write = |gzip: &[u8]| {
        let mut digest = PortableSha::start();
        digest.update(gzip);
        digest.finish(sha);
        *bytes = gzip.len() as u64;
        files_write::file_write(gz, gzip)
    };
    let written = match packed.data {
        Some(block) => block.with(|all| write(&all[..packed.size])),
        None => write(&[]),
    };
    if let Some(block) = packed.data {
        block.free();
    }
    if written {
        raws_delete::delete_later(raw);
    }
    written
}
