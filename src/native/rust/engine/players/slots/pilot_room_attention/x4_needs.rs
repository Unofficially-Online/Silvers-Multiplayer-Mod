//! Layout values for player attention checked against the C definitions at startup.

/// Byte offset of the component method that selects independent attention.
pub const OWN: usize = 702 * 8;
/// The computer entity's AI call stack.
pub const STACK: usize = 0x320;
/// The action block's selected attention level in the running script context.
pub const CONTEXT_LEVEL: usize = 0x128;
