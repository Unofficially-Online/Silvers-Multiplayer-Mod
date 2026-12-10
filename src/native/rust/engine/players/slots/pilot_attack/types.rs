//! Pilot attack's own constants (C: the PATK_* values of ours).

/// The stop reason a failed check reports (PATK_STOP_REASON).
pub const STOP_REASON: u32 = 240;
/// How far the walk up from a player goes to the object it controls (PATK_DEPTH).
pub const TREE_DEPTH: u32 = 16;
/// The most controlled objects a player's list may hold before the rule gives up (the list's sanity bound).
pub const CONTROLLED_LIMIT: usize = 4096;
