//! Session speech uses the sorted English line lengths, independent of the client's speech language.
//! The C loader validates the table and owns it for the whole session.
use core::cmp::Ordering;

use x4::image;

use super::c_api;
use super::state::STATE;
use super::types::{CALL_BYTES, SiteRecord};

/// Find a (page, line) key. A miss returns the table length, including for the empty table.
fn lookup(wanted: u64, count: u32, key: impl Fn(u32) -> u64) -> u32 {
    let (mut lo, mut hi) = (0, count);
    while lo < hi {
        let mid = lo + (hi - lo) / 2;
        match key(mid).cmp(&wanted) {
            Ordering::Less => lo = mid + 1,
            Ordering::Greater => hi = mid,
            Ordering::Equal => return mid,
        }
    }
    count
}

/// Search the same lexicographic order as the launcher's file writer.
pub fn search(page: u32, line: u32, count: u32) -> u32 {
    let wanted = (u64::from(page) << 32) | u64::from(line);
    lookup(wanted, count, |i| c_api::speech_line_key(i))
}

/// The pinned game factor, before the caller adds its own 0.6 seconds.
pub fn seconds(points: u32) -> f64 {
    f64::from(points) * 0.08
}

/// Check a registered call before putting the original bytes back in the block copy.
fn normalize(copy: &mut [u8], at: usize, site: SiteRecord) -> bool {
    let Some(call) = copy.get_mut(at..at + CALL_BYTES) else {
        return false;
    };
    if call != site.patched {
        return false;
    }
    call.copy_from_slice(&site.original);
    true
}

/// The block hash may disregard exactly the duration call that the gate installed.
pub fn unpatch(copy: &mut [u8], block: u32) -> bool {
    let site = STATE.duration.get();
    site.on == 0 || normalize(copy, c_api::duration_rva().wrapping_sub(block) as usize, site)
}

/// Distinguish a lost duration call from a change elsewhere in the block.
pub fn held() -> bool {
    let site = STATE.duration.get();
    if site.on == 0 {
        return true;
    }
    let mut bytes = [0; CALL_BYTES];
    image::address(c_api::duration_rva()).read_slice(&mut bytes) && bytes == site.patched
}

#[cfg(test)]
mod tests {
    use super::{lookup, normalize, seconds};

    /// Exercise exact keys, a missing page and an empty table.
    #[test]
    fn counts_and_misses_are_language_independent() {
        let keys = [3, 11, (1 << 32) + 3];
        let key = |i: u32| keys[i as usize];
        assert_eq!(lookup(3, 0, key), 0);
        assert_eq!(lookup(3, 3, key), 0);
        assert_eq!(lookup(11, 3, key), 1);
        assert_eq!(lookup(keys[2], 3, key), 2);
        assert_eq!(lookup(4, 3, key), 3);
        assert_eq!(seconds(40).to_bits(), 3.2_f64.to_bits());
    }

    /// Leave a changed call site untouched when producing the original image view.
    #[test]
    fn only_the_installed_call_can_be_normalized() {
        let mut site = super::super::types::EMPTY_SITE;
        site.patched = [1, 2, 3, 4, 5];
        let mut copy = [7, 1, 2, 3, 4, 5];
        assert!(!normalize(&mut copy, 0, site));
        assert!(normalize(&mut copy, 1, site));
        assert_eq!(copy, [7, 0, 0, 0, 0, 0]);
        assert!(!normalize(&mut copy, 1, site));
        assert!(!normalize(&mut copy, 2, site));
    }
}
