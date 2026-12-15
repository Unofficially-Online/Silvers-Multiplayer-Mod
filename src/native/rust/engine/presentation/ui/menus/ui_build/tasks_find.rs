//! Capture a construction task by list and index. Resolve it with the local container at replay.
use x4::Address;
use x4::c::Reader;

use super::x4_needs::{TASK_LISTS, TASK_MAX, TASK_STRIDE, TASKS};

/// Reject reversed, partial and unreasonably large vectors.
fn count(begin: u64, end: u64) -> Option<u32> {
    let bytes = end.checked_sub(begin)?;
    (bytes.is_multiple_of(8) && bytes / 8 <= u64::from(TASK_MAX)).then_some((bytes / 8) as u32)
}

/// The vector on this container. A missing task block denotes two empty lists.
fn vector(container: Address, list: u32) -> Option<(Address, u32)> {
    if container.is_null() || list >= TASK_LISTS {
        return None;
    }
    let tasks = Reader::GATE.read::<u64>(container.offset(TASKS))?;
    if tasks == 0 {
        return Some((Address::new(0), 0));
    }
    let base = Address::new(tasks as usize).offset(list as usize * TASK_STRIDE);
    let [begin, end] = Reader::GATE.read::<[u64; 2]>(base)?;
    Some((Address::new(begin as usize), count(begin, end)?))
}

/// Look for the local ID in the queued list first, then the running list.
pub fn find(container: Address, id: u64) -> Option<(u32, u32)> {
    if id == 0 {
        return None;
    }
    for list in 0..TASK_LISTS {
        let (begin, len) = vector(container, list)?;
        for index in 0..len {
            if Reader::GATE.read::<u64>(begin.offset(index as usize * 8)) == Some(id) {
                return Some((list, index));
            }
        }
    }
    None
}

/// Zero means the task is gone and the batch skips this record.
pub fn at(container: Address, list: u32, index: u32) -> u64 {
    let Some((begin, len)) = vector(container, list) else { return 0 };
    if index >= len {
        return 0;
    }
    Reader::GATE.read::<u64>(begin.offset(index as usize * 8)).unwrap_or(0)
}

/// Task vector boundary cases, independent of the game process.
#[cfg(test)]
mod tests {
    use super::*;

    /// Counts measure IDs. Reject partial or reversed spans before indexing.
    #[test]
    fn vector_bounds() {
        assert_eq!(count(24, 16), None);
        assert_eq!(count(8, 8), Some(0));
        assert_eq!(count(8, 32), Some(3));
        assert_eq!(count(8, 33), None);
        assert_eq!(count(0, u64::from(TASK_MAX) * 8), Some(TASK_MAX));
        assert_eq!(count(0, u64::from(TASK_MAX + 1) * 8), None);
    }
}
