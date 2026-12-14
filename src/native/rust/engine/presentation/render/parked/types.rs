//! Parked's limit, its stop reason, the two opcodes of the branch byte and the status buffer.
use core::ffi::c_uint;

/// The most steps between two pictures (C's PARK_STRIDE_MAX).
pub const STRIDE_MAX: c_uint = 3600;
/// The gate's stop reason when a check failed (C's PARK_STOP_REASON).
pub const STOP_REASON: c_uint = 245;
/// X4's short `je` opcode (116): the step draws its picture.
pub const JE: u8 = 116;
/// Our short `jmp` opcode (235): the step ends without a picture.
pub const JMP: u8 = 235;
/// The Lua status method's buffer (`char text[256]`).
pub const STATUS_BYTES: usize = 256;
