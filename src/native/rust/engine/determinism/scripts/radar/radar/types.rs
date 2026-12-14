//! The radar row, X4's handler type and the registry origin's scope record (C's radar/types.h; the tests read
//! the rows field by field).
use x4::Cell;
use x4::c::{Opaque, c_char};

/// Rows between drains (C's RADAR_EVENT_LIMIT).
pub const LIMIT: usize = 4096;
/// The bytes of a row's script name (C's `char script[96]`, ai_script's text).
pub const SCRIPT_TEXT: usize = 96;
/// Fixture actors (C's ACTOR_CAPACITY).
pub const ACTOR_CAPACITY: u32 = 30;
/// The boot phase in which fixture actors get rows (C's `boot_phase == 3`: the session runs).
pub const PHASE_RUNNING: i32 = 3;

/// X4's OnGravidarHasScanned: (context, source, flags) (C's radar_fn).
pub type HandlerFn = extern "C" fn(Opaque, Opaque, u32);

/// One radar event of a fixture actor's script (C's radar_event).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct RadarEvent {
    /// The tick it came in.
    pub tick: u64,
    /// Events of fixture actors ever counted, this one included.
    pub ordinal: u64,
    /// The listening actor (1-based).
    pub actor: u32,
    /// The scanning actor (1-based), 0 when the source is no fixture actor.
    pub source: u32,
    /// X4's flags argument.
    pub flags: u32,
    /// The listening script's name.
    pub script: [c_char; SCRIPT_TEXT],
}

impl RadarEvent {
    /// An empty row (C's zeroed static table).
    pub const ZERO: RadarEvent =
        RadarEvent { tick: 0, ordinal: 0, actor: 0, source: 0, flags: 0, script: [0; SCRIPT_TEXT] };
}

/// The registry origin's scope record on our stack, by size only (S34): registry_origin.h links and fills it.
#[repr(C, align(8))]
pub struct OriginScope(pub Cell<[u8; 296]>);
