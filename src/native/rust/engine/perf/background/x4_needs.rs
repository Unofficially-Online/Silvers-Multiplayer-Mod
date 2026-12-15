//! The call right at the start of the pinned controller-skip window. Check both pins AND the
//! mapped call target. The site registry supplies the original-byte view for all later pin users.
use x4::data::{pathing_manager, universe};
use x4::facts::{Site, SiteKind};
use x4::{Needs, PinBuffer};

/// UniverseFrameUpdate -> WaitAndSwapBuffers, before ApplyQueuedOrders or the bank flip.
pub static JOIN: Site = Site::new(
    universe::proposed::pin::FRAME_UPDATE_PLAYER_CONTROLLER_SKIP.rva,
    &[],
    Some(&universe::proposed::function::FRAME_UPDATE),
    pathing_manager::function::WAIT_AND_SWAP_BUFFERS.rva,
    SiteKind::Call,
    0,
);

/// The first bytes of the caller pin include JOIN, registered with the patch library.
static NEEDS: Needs<2> = Needs([
    &universe::proposed::pin::FRAME_UPDATE_PLAYER_CONTROLLER_SKIP,
    &pathing_manager::function::WAIT_AND_SWAP_BUFFERS,
]);
/// Only the frame thread installs the observer and checks pins in this buffer.
static PINS: PinBuffer<{ NEEDS.largest() }> = PinBuffer::new();

/// Read through the registered sites so the same two fingerprints apply before, during and after
/// observation. A changed call that matches neither the original nor our installed call is refused.
pub fn pinned() -> bool {
    x4::require(&NEEDS, &PINS)
}
