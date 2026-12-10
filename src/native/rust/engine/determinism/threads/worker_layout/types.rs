//! Worker layout's own numbers and X4's batch record as the module walks it (C: worker_layout/types.h).
use x4::data::job_thread_manager::proposed::{MAX_WORKERS, MIN_WORKERS};
use x4::data::pathing_batch::proposed::SIZE;
use x4::data::pathing_manager::proposed::BATCHES_CAPACITY;
use x4::data::pathing_manager::{BATCH_NEXT, BATCHES, BATCHES_END, BATCHES_SECOND};

/// The gate's stop when a step finds no layout or the Jolt entry changed (WLAY_STOP_REASON).
pub const STOP_REASON: u32 = 224;
/// The fewest workers the layout takes: X4's own clamp's lower bound (WLAY_MIN).
pub const MIN: u32 = MIN_WORKERS;
/// The most workers the layout takes: X4's own clamp's upper bound (WLAY_MAX).
pub const MAX: u32 = MAX_WORKERS;
/// A batch's bytes in its vector: kind byte, then its agent list (count, sentinel, cursor) (WLAY_BATCH).
pub const BATCH_BYTES: usize = SIZE as usize;
/// The batch vectors: kind 0, then kind 1.
pub const VECTORS: usize = 2;
/// From one batch vector {begin, end, capacity} to the next.
pub const VECTOR_STRIDE: usize = BATCHES_SECOND - BATCHES;
/// From a vector's begin to its end word.
pub const VECTOR_END: usize = BATCHES_END - BATCHES;
/// From a vector's begin to its capacity word.
pub const VECTOR_CAPACITY: usize = BATCHES_CAPACITY - BATCHES;
/// From one vector's round-robin index (4 bytes read, 8 written) to the next.
pub const NEXT_STRIDE: usize = 8;
/// The first vector's round-robin index in the pathing manager (WLAY_NEXT).
pub const NEXT: usize = BATCH_NEXT;
