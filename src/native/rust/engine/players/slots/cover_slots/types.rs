//! Cover slots' own constants (C: the PCOV_* values of ours).

/// The stop reason a lost entry reports (PCOV_STOP_REASON; gate.c stops with it).
pub const STOP_REASON: u32 = 246;
/// The docked menu's readers with an entry jump (PCOV_READS).
pub const READERS: usize = 4;
/// Reader GetObjectCoverAbilityFaction (PCOV_R_ABILITY).
pub const READER_ABILITY: usize = 0;
/// Reader IsPlayerCoverable (PCOV_R_COVERABLE).
pub const READER_COVERABLE: usize = 1;
/// Reader CanPlayerActivateCoverAbility (PCOV_R_CAN).
pub const READER_CAN: usize = 2;
/// Reader GetPlayerCoverFaction (PCOV_R_COVER).
pub const READER_COVER: usize = 3;
/// How deep the blackboard walk goes before it takes what it found (the C's bound).
pub const BLACKBOARD_DEPTH: u32 = 64;
/// A cooldown time counts only above this (CanPlayerActivateCoverAbility's own test, restated as the C has it).
pub const COOLDOWN_SET_ABOVE: f64 = -0.9999;
/// The look row's key text: who piloted the ship and whether the ship and the player wore a cover, then NUL.
pub const LAST_KEY_BYTES: usize = 4;
