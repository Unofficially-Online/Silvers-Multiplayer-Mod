//! The frame's own call, the pending pass and its two calls through the lock import.
use x4::data::{import, universe, zone};

use super::state::SITES;

/// The pass pinned by the C header's length and digest.
pub const PASS: u32 = zone::proposed::function::PENDING_PHYSICS_PASS.rva;
/// UniverseFrameUpdate calls the pass here.
pub const FRAME_CALL: u32 = universe::proposed::site::FRAME_UPDATE_CALL_PENDING_PASS_9FE427.rva;
/// Only this caller waits on a busy lock.
pub const FRAME_RETURN: u32 = universe::proposed::FRAME_UPDATE_RETURN_PENDING_PASS;
/// The original calls target the import slot of TryEnterCriticalSection.
pub const TRY_ENTER: u32 = import::global::TRY_ENTER_CRITICAL_SECTION.rva;
/// The two halves in their installation and restoration order.
pub const LOCK_CALLS: [u32; SITES] = [
    zone::proposed::site::PENDING_PHYSICS_PASS_TRY_LOCK_FIRST.rva,
    zone::proposed::site::PENDING_PHYSICS_PASS_TRY_LOCK_SECOND.rva,
];
