//! The module's own numbers (C's VEV_* macros that are not X4's; X4's come from the facts).

/// The view events dropped: cockpit, external, external target, floating (C's VEV_KINDS).
pub const KINDS: usize = 4;
/// Bytes of a site's pinned window before its call (C's VEV_PIN_BEFORE).
pub const PIN_BEFORE_BYTES: u32 = 112;
/// Bytes of a site's pinned window (C's VEV_PIN_SIZE).
pub const PIN_BYTES: u32 = 128;
/// The flags a dispatched event's deleting destructor gets from PostEvent: free it.
pub const DELETE_FREES: u32 = 1;
