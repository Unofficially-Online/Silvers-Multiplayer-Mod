//! Player navigation upkeep's branches, constants and the mirrors of nav_cadence's records it hands over.

/// Which branch X4's authority test takes for the player controller (C: NAV_PLAYER_MANUAL, _PARKED, _AUTOPILOTED).
#[derive(Clone, Copy, PartialEq, Eq)]
#[repr(i32)]
pub enum Branch {
    /// The player flies: no Agent upkeep.
    Manual = 0,
    /// The Agent branch without the autopilot flag (parked controls).
    Parked = 1,
    /// The autopilot flag is set.
    Autopiloted = 2,
}

impl Branch {
    /// C's enum value.
    pub const fn value(self) -> i32 {
        self as i32
    }
}

/// The argument X4's authority test passes to the controller's assist query (edx 0).
pub const ASSIST_ARGUMENT: u8 = 0;
/// No frame seen yet (C's UINT64_MAX).
pub const TICK_NONE: u64 = u64::MAX;
/// The boot phase in which frames are admitted.
pub const BOOT_PHASE_ADMITTED: i32 = 3;
/// nav_cadence's actor for a row that is not a fixture ship's.
pub const ROW_ACTOR_NONE: u32 = 0;

/// The refresh cadence counters nav_cadence fills around one call (C's nav_cadence_sample, on the caller's stack).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct CadenceSample {
    /// The call's game time.
    pub time: f64,
    /// The params deadline seen.
    pub params: f64,
    /// The probe deadline seen.
    pub probe: f64,
    /// The params refresh was on.
    pub params_on: u8,
    /// The probe was on.
    pub probe_on: u8,
    /// C's padding (zero here; indeterminate on C's stack, never read).
    pub pad_after_probe_on: [u8; 2],
    /// 1 when nav_cadence filled the record.
    pub valid: u32,
}

/// A ship's refresh state after an upkeep call (C's nav_cadence_state).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct ShipState {
    /// The gate tick.
    pub tick: u64,
    /// The parameter refresh deadline.
    pub params: f64,
    /// The obstacle-probe deadline.
    pub probe: f64,
    /// The ship's attention (-1 unreadable).
    pub attention: i32,
    /// The Agent's flight behaviour's vtable RVA.
    pub behaviour: u32,
    /// The parameter refresh is on.
    pub params_on: u8,
    /// The probe is on.
    pub probe_on: u8,
    /// The controller has a probe block.
    pub probe_present: u8,
    /// The main body's scene role.
    pub body: u8,
    /// The zone's scene role.
    pub zone_scene: u8,
    /// The avoidance flags.
    pub avoid: u8,
    /// C's tail padding.
    pub pad: [u8; 2],
}

impl ShipState {
    /// All zero (C's static storage).
    pub const ZERO: ShipState = ShipState {
        tick: 0,
        params: 0.0,
        probe: 0.0,
        attention: 0,
        behaviour: 0,
        params_on: 0,
        probe_on: 0,
        probe_present: 0,
        body: 0,
        zone_scene: 0,
        avoid: 0,
        pad: [0; 2],
    };
}
