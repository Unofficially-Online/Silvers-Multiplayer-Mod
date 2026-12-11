//! The save folder's volume (C: periodic_save/c_kept_volume.h, psave_gzip_volume): gzip runs off the step
//! only on a drive-letter volume with PSAVE_GZIP_FREE bytes free for us and no seek penalty (an SSD); a test
//! may answer for Windows.
use x4::os;

use super::state::STATE;
use super::types::{GZIP_FREE, PATH_UNITS};

/// 1 when `folder` (0-terminated) is on a drive letter with room and no seek penalty; a test's answer first.
pub fn gzip_volume(folder: &[u16]) -> i32 {
    let test = STATE.gzip_volume_test.get();
    if test >= 0 {
        return test;
    }
    let mut root = [0u16; PATH_UNITS];
    if !os::volume_path(folder, &mut root) {
        return 0;
    }
    match os::disk_free_for_caller(folder) {
        Some(avail) if avail >= GZIP_FREE => {}
        _ => return 0,
    }
    // a drive letter only (a mounted folder or a share: the level)
    let length = root.iter().position(|&unit| unit == 0).unwrap_or(root.len());
    if length < 2 || root[1] != u16::from(b':') {
        return 0;
    }
    // C's _snwprintf(device, MAX_PATH, L"\\\\.\\%c:", root[0])
    let device =
        [u16::from(b'\\'), u16::from(b'\\'), u16::from(b'.'), u16::from(b'\\'), root[0], u16::from(b':'), 0];
    i32::from(os::drive_seek_penalty(&device) == Some(false))
}
