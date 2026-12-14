//! The scanned sectors marked for gravidar_wide's zone sort (C's gscan_marks, gscan_arm): the pass reads the zone
//! groups only for the players' entries and the turn's sectors from the cursor.
use x4::data::gravidar;
use x4::{Address, gate};

use super::c_api::{
    run_pin_ok, scan_marks_install, schedule_cursor, schedule_ready, schedule_slot, schedule_step,
};
use super::sectors_find::find_indices;
use super::state::STATE;
use super::types::MAX;

/// The sectors this step's pass scans marked 1 in `marks` (one byte per sector of the worker's list): 1 when marked,
/// 0 when the zone sort keeps X4's whole order (not armed, or the AI schedule's sample is not this step's).
pub fn write_marks(worker: Address, marks: &mut [u8]) -> i32 {
    let count = marks.len();
    if !STATE.scan_on.is_set() {
        return 0;
    }
    let slot = schedule_slot();
    let cursor_read =
        if count != 0 && schedule_ready(worker) && !slot.is_null() { slot.read::<u64>() } else { None };
    let Some(mut cursor) = cursor_read.filter(|&cursor| cursor == schedule_cursor()) else {
        STATE.scan_all.bump();
        return 0;
    };
    marks.fill(0);
    // Run's turn: an entry past the list is skipped.
    let mut left = schedule_step(count as u64);
    while left != 0 {
        if cursor < count as u64 {
            marks[cursor as usize] = 1;
        }
        cursor = if cursor + 1 < count as u64 { cursor + 1 } else { 0 };
        left -= 1;
    }
    let mut others = [0u64; MAX];
    let n = if STATE.installed.is_set() { find_indices(worker, &mut others, false).0 } else { 0 };
    let own = worker.offset(gravidar::PLAYER_SECTOR_INDEX).load_plain::<u64>();
    if own < count as u64 {
        marks[own as usize] = 1;
    }
    for &other in &others[..n] {
        if other < count as u64 {
            marks[other as usize] = 1;
        }
    }
    let sorted: u64 = marks.iter().map(|&mark| u64::from(mark)).sum();
    STATE.scan_steps.bump();
    STATE.scan_sorted.set(STATE.scan_sorted.get().wrapping_add(sorted));
    1
}

/// gate.gravidar_scanned(): on the UI thread before the first frame, Run pinned: the marks handed to gravidar_wide.
pub fn write_marks_armed() -> bool {
    if !gate::active() || gate::tick() != 0 || !gate::on_frame_thread() || !run_pin_ok() {
        return false;
    }
    STATE.scan_on.set(true);
    scan_marks_install();
    true
}
