//! Turret boot's constants and the update's type (C: determinism/random/turret_boot/types.h).
use x4::c::Opaque;

/// X4's weapon-mode update (the ship's turret manager, the turret); C's tboot_update_fn.
pub type UpdateFn = extern "C" fn(Opaque, Opaque);
/// The admitted boot phase (C's `boot_phase == 3`).
pub const PHASE_ADMITTED: i32 = 3;
