//! Reading the processor and the other X4 (C's chome_alive, chome_caches, chome_ids).
use x4::{os, thread};

use super::c_api;
use super::state::STATE;
use super::types::{CACHES, Cache, Core, INFO_MAX, PROCESSORS};

/// SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX: RelationProcessorCore.
const RELATION_CORE: u32 = 0;
/// RelationCache.
const RELATION_CACHE: u32 = 2;
/// Offsets in one record: Relationship, Size; CACHE_RELATIONSHIP Level, CacheSize, GroupMask.Mask;
/// PROCESSOR_RELATIONSHIP EfficiencyClass, GroupMask[0].Mask.
const AT_SIZE: usize = 4;
/// Cache.Level.
const AT_LEVEL: usize = 8;
/// Cache.CacheSize.
const AT_CACHE_BYTES: usize = 12;
/// Cache.GroupMask.Mask.
const AT_CACHE_MASK: usize = 40;
/// Processor.EfficiencyClass.
const AT_SPEED: usize = 9;
/// Processor.GroupMask[0].Mask.
const AT_CORE_MASK: usize = 32;

/// The process `pid` still runs (this process always).
pub fn alive(pid: i32) -> bool {
    if pid as u32 == os::process_id() {
        return true;
    }
    let Some(process) = os::open_process_to_wait(pid as u32) else {
        return false;
    };
    let alive = process.wait(0) == thread::WAIT_TIMED_OUT;
    process.close();
    alive
}

/// `N` bytes at `at` of the record bytes (0 past their end: C read them unguarded).
fn bytes_at<const N: usize>(info: &[u8], at: usize) -> [u8; N] {
    let mut out = [0u8; N];
    if let Some(part) = info.get(at..at + N) {
        out.copy_from_slice(part);
    }
    out
}

/// Every L3 cache into `caches` (their count in `n`) and every core into the state; false when Windows
/// does not answer (or more than 1 MiB).
pub fn caches(caches: &mut [Cache; CACHES], n: &mut usize) -> bool {
    *n = 0;
    STATE.core_count.set(0);
    let mut size = 0u32;
    os::logical_processor_information(os::RELATION_ALL, None, &mut size);
    if size == 0 || size > INFO_MAX {
        return false;
    }
    let Some(block) = os::heap_alloc(size as usize) else {
        return false;
    };
    let info = c_api::heap_bytes(block, size as usize);
    let ok = os::logical_processor_information(os::RELATION_ALL, Some(&mut *info), &mut size);
    let mut o = 0usize;
    while ok && o < size as usize {
        let record = &info[o..size as usize];
        let length = u32::from_le_bytes(bytes_at(record, AT_SIZE)) as usize;
        if length == 0 {
            break;
        }
        let relation = u32::from_le_bytes(bytes_at(record, 0));
        if relation == RELATION_CACHE && bytes_at::<1>(record, AT_LEVEL)[0] == 3 && *n < CACHES {
            caches[*n] = Cache {
                mask: u64::from_le_bytes(bytes_at(record, AT_CACHE_MASK)),
                bytes: u32::from_le_bytes(bytes_at(record, AT_CACHE_BYTES)),
            };
            *n += 1;
        }
        let count = STATE.core_count.get() as usize;
        if relation == RELATION_CORE && count < PROCESSORS {
            let core = Core {
                mask: u64::from_le_bytes(bytes_at(record, AT_CORE_MASK)),
                speed: u32::from(bytes_at::<1>(record, AT_SPEED)[0]),
            };
            STATE.cores.set_at(count, core);
            STATE.core_count.set(count as u32 + 1);
        }
        o += length;
    }
    os::heap_free(block);
    ok
}

/// The CPU sets of the processors in `mask` into `out`; how many.
pub fn ids(mask: u64, out: &mut [u32]) -> u32 {
    let mut n = 0usize;
    for lp in 0..PROCESSORS {
        let id = STATE.id.at(lp);
        if (mask >> lp) & 1 != 0 && id != 0 {
            out[n] = id;
            n += 1;
        }
    }
    n as u32
}
