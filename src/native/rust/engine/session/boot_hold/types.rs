//! The boot hold's numbers: the wake vectors' bounds and the status buffer.

/// Context pointers one wake vector may hold before its count is called unreadable (C's 0x1000000).
pub const WAKE_VECTOR_MOST: usize = 0x100_0000;

/// Bytes of one context pointer in a wake vector.
pub const POINTER_BYTES: usize = 8;

/// Bytes of the Lua status buffer (C's char out[512]).
pub const STATUS_BYTES: usize = 512;

/// The pending counts' value when the vectors were unreadable (C's UINT64_MAX).
pub const UNREAD: u64 = u64::MAX;

/// X4's AIDirector::Move as the redirected call reaches it (C's boot_hold_fn).
pub type MoveFn = extern "C" fn(x4::c::Opaque);
/// The gate's thunk page offset of the hold's slot (BOOT_HOLD_THUNK; x4/thunk_emit.h's THUNK_JUMP recipe).
pub const HOLD_SLOT_OFFSET: u32 = 2032;
