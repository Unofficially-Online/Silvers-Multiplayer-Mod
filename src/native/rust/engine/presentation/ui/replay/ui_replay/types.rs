//! The UI replay's wire format, limits and records (C's ui_replay/types.h, the parts this module holds).
use x4::CText;

/// The section's version byte.
pub const VERSION: u8 = 1;
/// A section's header: version, capture tick (two bytes), event count.
pub const HEAD: usize = 4;
/// The longest section (INPUT_MUX_MAX less the container and this section's header).
pub const SECTION_MAX: usize = 236;
/// The longest event staging takes.
pub const EVENT_MAX: usize = 200;
/// The longest event this client queues (a tick's blob first holds the stock record).
pub const EVENT_FIT: usize = 160;
/// Events in one section at most.
pub const EVENTS_MAX: usize = 32;
/// This client's event queue.
pub const QUEUE: usize = 64;
/// Staged sections per slot (by apply tick).
pub const RING: usize = 64;
/// A component reference on the wire: runtime ID (8) and portable check (4).
pub const REF: usize = 12;
/// The target element's offset bytes on the wire.
pub const OFFSET: usize = 16;
/// The refusal ring.
pub const REFUSALS: usize = 32;
/// A refusal's detail text.
pub const DETAIL: usize = 120;
/// The last autopilot place text (UIREP_DETAIL + 48).
pub const AP_LAST: usize = DETAIL + 48;
/// The captured X4 functions (C's UIREP_HOOKS).
pub const HOOKS: u32 = 62;
/// The events family's Lua globals (numbered 1.. on the wire).
pub const LUA_GLOBALS: u8 = 2;
/// The last UI route's frames the status shows.
pub const ROUTE_SHOWN: usize = 6;
/// The activity diagnostics rows and frames per row (their text's buffer).
pub const ACT_ROWS: usize = 4;
/// Frames per activity diagnostics row.
pub const ACT_FRAMES: usize = 8;
/// Pilot slots (players/input's PILOT_SLOTS).
pub const PILOT_SLOTS: usize = 8;

/// The replay's own ops on the wire.
pub mod op {
    /// A travel activity starts.
    pub const ACTIVITY_START: u32 = 1;
    /// A travel activity stops.
    pub const ACTIVITY_STOP: u32 = 2;
    /// The soft target set.
    pub const TARGET_SET: u32 = 3;
    /// The soft target cleared.
    pub const TARGET_CLEAR: u32 = 4;
    /// A generic captured call.
    pub const CALL: u32 = 5;
    /// The orders cleared.
    pub const ORDERS_CLEAR: u32 = 0x41;
    /// The orders cleared, second form.
    pub const ORDERS_CLEAR2: u32 = 0x42;
    /// A Lua-run call of the orders family.
    pub const LUA_CALL: u32 = 0x43;
    /// A queue editor call.
    pub const QUEUE: u32 = 0x44;
    /// A queue editor parameter.
    pub const QUEUE_PARAM: u32 = 0x45;
    /// A queue editor list parameter.
    pub const QUEUE_LIST: u32 = 0x46;
    /// A Lua C global of the events family.
    pub const LUA_GLOBAL: u32 = 0x47;
    /// A mission action (players/missions/ui_missions).
    pub const MISSION: u32 = 0x48;
    /// A conversation action (players/missions/ui_missions).
    pub const CONVERSATION: u32 = 0x49;
    /// Component slot player actions (presentation/ui/menus/ui_compslot's UICS_OP).
    pub const COMPSLOT: u32 = 0x08;
    /// The trade family's Lua-run op (UITRADE_OP_LUA).
    pub const TRADE_LUA: u32 = 0x58;
    /// The trade family's FFI op (UITRADE_OP_FFI).
    pub const TRADE_FFI: u32 = 0x59;
    /// One inventory button click (UIINV_OP_CLICK).
    pub const INVENTORY_CLICK: u32 = 0x90;
    /// A part of a build or assets batch (UIBUILD_OP_PART).
    pub const BUILD_PART: u32 = 0x50;
    /// A part of a faction call's record (UIFAC_OP_PART).
    pub const FACTION_PART: u32 = 0x5a;
}

/// The inventory family's click kinds (UIINV_KINDS).
pub const INVENTORY_KINDS: u8 = 11;

/// The families (players/input/pilot_inputs' UIREP_FAMILY_*), as bits of the armed set.
pub mod family {
    /// Travel activity starts and stops.
    pub const TRAVEL: u32 = 1;
    /// The soft target.
    pub const TARGET: u32 = 2;
    /// The orders' clear and Lua-run calls.
    pub const ORDERS: u32 = 4;
    /// The queue editor.
    pub const QUEUE: u32 = 128;
    /// The events family's Lua globals.
    pub const EVENTS: u32 = 256;
    /// The inventory family's clicks.
    pub const INVENTORY: u32 = 524_288;
}

/// One captured event of this client's queue (C's uirep_event).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Event {
    /// Its op.
    pub op: u8,
    /// Its bytes in `data`.
    pub length: u8,
    /// Its data.
    pub data: [u8; EVENT_MAX],
}

/// One staged section of a slot at an apply tick (C's uirep_staged).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Staged {
    /// The apply tick.
    pub tick: u64,
    /// 1 when staged.
    pub present: u32,
    /// Its bytes in `bytes`.
    pub length: u32,
    /// The section as the wire carried it.
    pub bytes: [u8; SECTION_MAX],
    /// C's tail padding, zeroed explicitly.
    pub pad: [u8; 4],
}

impl Staged {
    /// A cleared entry (C's memset to 0).
    pub const EMPTY: Staged = Staged { tick: 0, present: 0, length: 0, bytes: [0; SECTION_MAX], pad: [0; 4] };
}

/// One refusal row for the probe's log (C's uirep_refusal).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Refusal {
    /// The tick it was noted at (stats.issued).
    pub tick: u64,
    /// What was refused.
    pub what: CText,
    /// Why.
    pub why: CText,
    /// A detail text, 0-terminated.
    pub detail: [u8; DETAIL],
}

impl Refusal {
    /// A cleared row.
    pub const EMPTY: Refusal = Refusal { tick: 0, what: CText::NULL, why: CText::NULL, detail: [0; DETAIL] };
}

impl Event {
    /// A cleared event.
    pub const EMPTY: Event = Event { op: 0, length: 0, data: [0; EVENT_MAX] };
}
