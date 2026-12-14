//! Travel determinism's limits and constants (C: determinism/navigation/travel_determinism/types.h).

/// Parts of the MoveWorker's work before the pathing release that are timed.
pub const PRE_PARTS: usize = 7;
/// Parts of its work after the pathing join that are timed.
pub const POST_PARTS: usize = 6;
/// Members of one batch at most (path_determinism's PATH_DET_CAPACITY).
pub const CAPACITY: u64 = 131_072;
/// The seed domain of the batch jobs' keys ("X4LTRAVE").
pub const DOMAIN: u64 = 0x5834_4c54_5241_5645;
/// FNV-1a's offset basis: a pass's order hash before its first batch.
pub const FNV_OFFSET: u64 = 0xcbf2_9ce4_8422_2325;
/// The boot phase in which the session's frames are admitted.
pub const PHASE_ADMITTED: i32 = 3;
/// A pass not yet seen (C's UINT64_MAX).
pub const NO_TICK: u64 = u64::MAX;
/// The timed parts before the release, by index (PATH_JOIN's pre_* and the status row's sum_pre_*).
pub const PRE_NAMES: [&str; PRE_PARTS] =
    ["trace", "ai_sched", "gravidar", "settle", "modules", "tempzone", "routes"];
/// The timed parts after the join, by index (post_* and sum_post_*).
pub const POST_NAMES: [&str; POST_PARTS] = ["tsnap", "trace", "tempzone", "stamp", "events", "routes"];
