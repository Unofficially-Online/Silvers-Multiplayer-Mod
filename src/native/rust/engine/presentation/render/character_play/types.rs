//! Modes, the fields captured for each decision and the character manager's call arguments.
use x4::c::Opaque;

/// Forward manager calls without recording decisions.
pub const OFF: i32 = 0;
/// Record calls while leaving the manager's draw stream alone.
pub const OBSERVE: i32 = 1;
/// Load missing assets synchronously and isolate the play's random draws.
pub const SYNC: i32 = 2;
/// Valid asset entry whose resident pointer is null.
pub const ABSENT: u8 = 0;
/// Asset entry with a resident object.
pub const RESIDENT: u8 = 1;
/// Unavailable manager or invalid asset entry.
pub const INVALID: u8 = 2;
/// Attention level when the asking body cannot be identified.
pub const UNKNOWN: i32 = -1;
/// Attention sentinel for a player Move.
pub const PLAYER: i32 = 12;
/// Movement site identifying the player's body.
pub const PLAYER_MOVE: u32 = 2;
/// No view scope is active on this thread.
pub const VIEW_NONE: u32 = 0;
/// Number of view scope counters shared with C.
pub const SCOPES: u32 = 7;
/// Capacity of the diagnostic ring in decisions.
pub const RING: u64 = 4096;
/// Per-frame capacity for distinct asset pairs and caller words.
pub const PAIRS: u32 = 256;
/// Number of distinct missed keys tracked for later residency.
pub const MEASURE: u32 = 2048;
/// Maximum number of asset keys to touch periodically.
pub const KEEP: u32 = 128;
/// Minimum number of ticks between touches of the retained keys.
pub const INTERVAL: u64 = 30;
/// Completion wait limit for one native synchronous request in milliseconds.
pub const WAIT_MS: u32 = 5000;
/// Flags passed to the manager when queueing a synchronous load.
pub const QUEUE_SYNC: u32 = 0x21;
/// Seed domain for the manager play decision.
pub const PLAY_DOMAIN: u64 = 0x5834_4c43_4841_5231;
/// Seed domain for the idle and overlay draws.
pub const LOOKS_DOMAIN: u64 = 0x5834_4c4c_4f4f_4b53;

/// The nine trailing arguments, including the exact bits of the three stack floats.
#[repr(C)]
pub struct Args {
    /// Arguments following the motion key in their original order.
    pub words: [u64; 9],
}

/// One published play or lookup. The ring is C-owned so the test program sees these same records.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct PlayRow {
    /// Issued simulation tick at capture.
    pub tick: u64,
    /// Character asset key, also used for lookup-only rows.
    pub character: u64,
    /// Motion asset key for a play.
    pub motion: u64,
    /// Random word on entry to the manager call.
    pub caller: u64,
    /// Temporary random word for a keyed play.
    pub seed: u64,
    /// Random word observed before restoring the caller's state.
    pub exit: u64,
    /// Frame call ordinal, or the unsigned maximum for a lookup.
    pub ordinal: u32,
    /// Ordinal of this character and motion pair within the frame.
    pub pair: u32,
    /// Counted random steps, or the unsigned maximum if uncountable.
    pub draws: u32,
    /// Accumulated synchronous load time in microseconds.
    pub load_us: u32,
    /// Residency before loading, in character then motion order.
    pub before: [u8; 2],
    /// Per-key outcome, zero for no attempt, one for success and two for failure.
    pub loaded: [u8; 2],
    /// Low play return byte, lookup outcome or distance rejection code.
    pub result: u8,
    /// Play mode when the row was started.
    pub mode: u8,
    /// Attention level or the player or unknown sentinel.
    pub level: i8,
    /// View scope observed while recording a lookup.
    pub scope: u8,
    /// First six stack locations retained for a lookup.
    pub from: [u32; 6],
    /// Portable identity of the asking body when known.
    pub npc: u64,
}

/// NPC activation entry with the original seven argument words.
pub type Activate = extern "C" fn(Opaque, u64, u64, u64, u64, u64, u64, u64) -> u64;
/// Asset manager entry used to touch resident keys.
pub type GetAsset = extern "C" fn(Opaque, u64, u32, u32) -> u64;
/// Manager play entry including every trailing argument word.
pub type Play = extern "C" fn(Opaque, u64, u64, u64, u64, u64, u64, u64, u64, u64, u64, u64) -> u64;
/// Manager overlay entry receiving the original eight arguments.
pub type Overlay = extern "C" fn(Opaque, u64, u64, u64, u64, u64, u64, u64, u64) -> u64;
/// Exponential draw used to choose the next idle interval.
pub type Idle = extern "C" fn(f64) -> f64;
