//! Virtual players' own numbers and records (C: virtual_players/types.h): the region, neighbour, census and store
//! records C's kept tables, the pilot slots and the tests share, and the controller lookup's function type.
use x4::c::Opaque;
use x4::{Address, CText};

/// Player slots 1..N that keep a store (VPL_SLOTS_MAX).
pub const SLOTS_MAX: usize = 8;
/// Bytes of the whole region block at most (VPL_BLOCK_MAX).
pub const BLOCK_MAX: usize = 0x600;
/// Guard pages watched (VPL_GUARD_COUNT).
pub const GUARD_COUNT: usize = 7;
/// Bytes of one guard page (C's literal 4096).
pub const PAGE: usize = 4096;
/// Regions in the kept table (VPL_REGION_COUNT).
pub const REGIONS: usize = 35;
/// Neighbours in the kept table (VPL_NEIGHBOUR_COUNT).
pub const NEIGHBOURS: usize = 13;
/// Handlers in the kept table (VPL_HANDLER_COUNT).
pub const HANDLERS: usize = 31;
/// Unknown or addon registrations listed at most (VPL_CENSUS_LIST).
pub const CENSUS_LIST: usize = 48;
/// The InputMapping multimaps: action, state, range.
pub const MAP_KINDS: usize = 3;
/// The class mask of every class (C's 0xffu).
pub const ALL_CLASSES: u32 = 0xff;
/// FNV-1a's 64-bit offset basis.
pub const FNV_OFFSET: u64 = 0xcbf2_9ce4_8422_2325;
/// FNV-1a's 64-bit prime.
pub const FNV_PRIME: u64 = 0x0000_0100_0000_01b3;
/// Steps of the census walk's first descent at most.
pub const DESCENT_STEPS: u32 = 4096;
/// Steps of the census walk at most.
pub const WALK_STEPS: u32 = 8192;
/// Census attempts before it is given up (census = -1).
pub const CENSUS_TRIES: u32 = 600;

/// A region's class (C's VPL_SIM .. VPL_CLASSES).
pub mod class {
    /// Simulation state, swapped per slot.
    pub const SIM: u32 = 1;
    /// Device input.
    pub const DEVICE: u32 = 2;
    /// Local presentation state.
    pub const LOCAL: u32 = 3;
    /// Options.
    pub const OPTION: u32 = 4;
    /// Shared state.
    pub const SHARED: u32 = 5;
    /// Configuration.
    pub const CONFIG: u32 = 6;
    /// Classes (an array length).
    pub const CLASSES: usize = 7;
}

/// Where a region lives (C's VPL_BASE_IMAGE, VPL_BASE_PLAYER).
pub mod base {
    /// An X4 image global (9.00 RVA).
    pub const IMAGE: u8 = 0;
    /// An offset in the player object.
    pub const PLAYER: u8 = 1;
}

/// An InputMapping handler's kind (C's VPL_H_*).
pub mod handler {
    /// Not in the table.
    pub const UNKNOWN: u32 = 0;
    /// PlayerController flight.
    pub const FLIGHT: u32 = 1;
    /// The player entity.
    pub const PLAYER: u32 = 2;
    /// Weapon triggers.
    pub const WEAPON: u32 = 3;
    /// HUD.
    pub const HUD: u32 = 4;
    /// First person.
    pub const WALK: u32 = 5;
    /// GameClient.
    pub const CLIENT: u32 = 6;
    /// Widgets and menus.
    pub const UI: u32 = 7;
    /// AddonManager.
    pub const ADDON: u32 = 8;
    /// Kinds (an array length).
    pub const KINDS: usize = 9;
}

/// One region of the block (C's vpl_region): kept C's table, read in place.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Region {
    /// base::IMAGE or base::PLAYER.
    pub base: u8,
    /// Its class.
    pub cls: u8,
    /// 9.00 RVA or offset in the player.
    pub offset: u32,
    /// Bytes.
    pub size: u32,
    /// Its name in the rows.
    pub name: CText,
    /// 1: one component pointer (hashed by its portable identity).
    pub pointer: u8,
}

/// An engine global on a guard page that belongs to another subsystem (C's vpl_neighbour).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Neighbour {
    /// 9.00 RVA.
    pub offset: u32,
    /// Bytes.
    pub size: u32,
    /// Its name in the rows.
    pub name: CText,
}

/// One unknown or addon InputMapping registration (C's vpl_census_entry).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct CensusEntry {
    /// The multimap: 0 action, 1 state, 2 range.
    pub kind: u8,
    /// The handler's kind.
    pub cls: u8,
    /// The registration's ID.
    pub id: u16,
    /// The handler's RVA (raw offset from the base), 0xffffffff outside the image.
    pub rva: u32,
}
x4::plain_struct!(CensusEntry { kind, cls, id, rva });

impl CensusEntry {
    /// Zeros (C's static initial value).
    pub const ZERO: Self = Self { kind: 0, cls: 0, id: 0, rva: 0 };
}

/// A slot's stored SIM block (C's vpl_store).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Store {
    /// The block's bytes.
    pub data: [u8; BLOCK_MAX],
    /// Bytes in use.
    pub length: u32,
    /// 1 once gathered.
    pub valid: i32,
}
x4::plain_struct!(Store { data, length, valid });

impl Store {
    /// Zeros (C's static initial value).
    pub const ZERO: Self = Self { data: [0; BLOCK_MAX], length: 0, valid: 0 };
}

/// X4's PlayerController lookup from the game object (C's vpl_controller_fn; the tests' stand-in).
pub type ControllerFn = extern "C" fn(Opaque) -> Opaque;

/// What 'observe' runs on (C's vpl_env): the image (or a test region) and the controller lookup.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Env {
    /// The image base (production) or a test region.
    pub base: Address,
    /// X4's player_controller (0x9fc550) or the tests' stand-in.
    pub controller: Option<ControllerFn>,
}

impl Env {
    /// Zeros (C's static initial value).
    pub const ZERO: Self = Self { base: Address::NULL, controller: None };
}
