//! The row limit, the reading bounds and the patch's shape (C's nested_action/types.h and nested_action.h); the
//! row is npc_action's mirror of C's nested_action_sample.
use x4::Cell;

pub use super::super::npc_action::types::Sample;

/// Rows between drains (C's NESTED_ACTION_LIMIT).
pub const LIMIT: usize = 16384;
/// Nesting deeper than this is a fault.
pub const DEPTH_MAX: u32 = 64;
/// A program longer than this many nodes is not read.
pub const NODES_MAX: u64 = 1_048_576;
/// Room a node type needs below the image's end.
pub const TYPE_ROOM: usize = 32;
/// FNV-1a's 64-bit offset basis (the program shape hash).
pub const FNV_OFFSET: u64 = 14_695_981_039_346_656_037;
/// FNV-1a's 64-bit prime.
pub const FNV_PRIME: u64 = 1_099_511_628_211;
/// Boot option bit 48: native_gate_npc_diag (the NPC trigger observer around each action).
pub const OPTION_NPC_DIAG: u64 = 1 << 48;
/// The session phase in which the observers run.
pub const PHASE_RUNNING: i32 = 3;
/// The thunk slot X4's action call reaches (x4/thunk_emit.h: THUNK_NESTED, to nested_action_run).
pub const ACTION_THUNK: x4::thunk::Slot = x4::thunk::Slot::at(1024);
/// The patched call's place in the 16-byte word (after X4's four bytes before the call).
pub const CALL_AT: usize = 4;
/// Bytes of `call rel32`.
pub const CALL_BYTES: usize = 5;
/// The byte after the call: the sixth byte of X4's 6-byte indirect call, now a nop.
pub const NOP: u8 = 0x90;
/// Bytes of the patched word (one 16-byte compare-and-swap).
pub const WORD_BYTES: usize = 16;

/// npc_trigger's action context on our stack, by size only (S34): npc_trigger.h links and fills it.
#[repr(C, align(8))]
pub struct TriggerScope(pub Cell<[u8; 72]>);
