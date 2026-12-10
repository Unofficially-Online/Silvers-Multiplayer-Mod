//! Pilot native's constants: the mode, the counts of its tables, the pilot's suppression lead, and the X4 facts
//! its pass reads.
use x4::data::{input, options, player, player_controller};
use x4::facts::{Field, Global};

/// The module's own 'native' capture mode (PNAT_MODE_NATIVE).
pub const MODE_NATIVE: u32 = 1;
/// Stock mode (PNAT_MODE_STOCK).
pub const MODE_STOCK: u32 = 2;
/// An InputMapping action (PNAT_ACTION).
pub const KIND_ACTION: u32 = 0;
/// An InputMapping state (PNAT_STATE).
pub const KIND_STATE: u32 = 1;
/// An InputMapping range (PNAT_RANGE).
pub const KIND_RANGE: u32 = 2;
/// The kinds of input (PNAT_KINDS).
pub const KINDS: u32 = 3;
/// The refusal log's entries (PNAT_REFUSAL_RING).
pub const REFUSAL_RING: u32 = 64;
/// The routed PlayerController vtable slots (PNAT_SLOTS_ROUTED).
pub const ROUTED_SLOTS: u32 = 3;
/// The 16-byte entry patches in pnat_patches (PNAT_PATCH_COUNT).
pub const PATCH_COUNT: usize = 5;
/// Ticks between the take of the controls and the pilot's start (PILOT_SUPPRESS_LEAD, pilot_inputs').
pub const SUPPRESS_LEAD_TICKS: u32 = 3;

/// X4's flight-control byte (PNAT_FLIGHT).
pub const FLIGHT: Global = player_controller::global::INPUT_FLIGHT_CONTROL;
/// The player's autopilot ship ID, 0 when off (PNAT_AUTOPILOT).
pub const AUTOPILOT: Global = player::global::AUTOPILOT_SHIP_ID;
/// On a highway (PNAT_HIGHWAY).
pub const HIGHWAY: Global = player::global::ON_HIGHWAY;
/// The game option "stop the ship in menus" (PNAT_STOP_IN_MENU).
pub const STOP_IN_MENU: Global = options::global::OPTION_STOP_SHIP_IN_MENUS;
/// X4's control deactivation count (PNAT_COUNTER).
pub const DEACTIVATIONS: Global = player_controller::global::CONTROLS_DEACTIVATION_COUNT;
/// The PlayerController's "input contexts requested" byte (PNAT_CONTEXTS).
pub const CONTEXTS_REQUESTED: Global = player_controller::global::INPUT_CONTEXTS_REQUESTED;
/// The global holding X4's input object (PNAT_INPUT).
pub const INPUT: Global = input::global::MANAGER;
/// The ship a PlayerController flies (its +0x28).
pub const CONTROLLED: Field<*mut u8> = player_controller::proposed::CONTROLLED;
