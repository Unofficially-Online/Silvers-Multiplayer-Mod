//! The player timer's numbers and the function types of X4's Move and of the hooks other modules set (C's
//! players/player_timer/types.h, kept in C for the module's test and the Linux twin).
use x4::c::{Opaque, c_uint};

/// Seconds after the first admitted call's frame time that a player's first fleet rebuild is due.
pub const FIRST: f64 = 15.0;
/// Player objects the table keeps: X4's own player and one per slot.
pub const OBJECTS: usize = 9;
/// The stop reason of a failed check.
pub const STOP_REASON: u32 = 142;
/// The stand-in ID's tag: the table index + 1 in the low bits keys the Move's draws as an NPC's (move_rng).
pub const STAND_IN_TAG: u64 = 0xf1a7_e000_0000_0000;

/// U::Player::vfunc674, a player's Move (C's pt_fn).
pub type MoveFn = extern "C" fn(Opaque);
/// pilot_foot_body's scope opener: slot k whose scope opened around this player's Move, 0 none.
pub type SlotEnterFn = extern "C" fn(Opaque) -> c_uint;
/// pilot_foot_body's scope closer of slot k.
pub type SlotLeaveFn = extern "C" fn(c_uint);
/// pilot_foot_body's list of the slots' players X4 does not reach this frame: how many it wrote.
pub type SlotParkedFn = extern "C" fn(Opaque, *mut Opaque, c_uint) -> c_uint;
/// pilot_foot_body's per-object driver before such a Move, with the frame's time.
pub type SlotDriveFn = extern "C" fn(Opaque, f64);
/// pilot_foot_agent's: slot k's crowd agent gets its own index once its scope is open.
pub type SlotAgentFn = extern "C" fn(c_uint, Opaque);
/// hazard_check's hooks around every player's Move on the UI thread: (player, tick or 0, table index or 0).
pub type HazardFn = extern "C" fn(Opaque, u64, c_uint);
