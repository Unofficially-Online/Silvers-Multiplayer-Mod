//! Loadout order's limits, modes, call kinds and records (C: determinism/scripts/loadout_order/types.h).
use core::mem::offset_of;

use x4::data::{defensible, equipment_candidate, std_string, ware_list};
use x4::facts::Function;
use x4::{AtomicI64, Cell};

/// The call sites that go through our stubs.
pub const CALLS: usize = 6;
/// The rest loops replaced.
pub const DETOURS: usize = 2;
/// The gate stop asked for after any failure (170 UI lazy, 171 supply wants).
pub const STOP_REASON: u32 = 172;
/// Rows kept in the ring.
pub const RING: usize = 8192;
/// Macros shown in a row.
pub const SHOWN: usize = 4;
/// Nodes of a map (or entries of a list) we can put in order.
pub const NODES: usize = 64;
/// Bytes of a macro ID, its terminating zero included.
pub const NAME: usize = 96;
/// Bytes of a macro ID in a row, its terminating zero included.
pub const ROW_NAME: usize = 40;
/// Ticks a row window spans at most.
pub const WINDOW_TICKS: u64 = 600;
/// Bytes of one candidate entry of the pick's list.
pub const CANDIDATE_BYTES: usize = equipment_candidate::SIZE as usize;

x4::c_enum! {
    /// What the module does (native_gate_loadout_order); C's ll_mode.
    pub Mode: i32 {
        /// Not armed.
        OFF = 0,
        /// The calls are counted and rowed; X4's order stays.
        OBSERVE = 1,
        /// The default: the maps and lists are put in macro ID order.
        CANONICAL = 2,
    }
}

/// The six calls by index (C's LL_WARES .. LL_PICK; rows name them by the kept C table's names).
pub mod call {
    /// The ware list's sort.
    pub const WARES: usize = 0;
    /// The ammunition generator.
    pub const AMMO: usize = 1;
    /// The deployable generator.
    pub const DEPLOYABLE: usize = 2;
    /// The unit generator.
    pub const UNIT: usize = 3;
    /// The existing-users walk.
    pub const EXISTING: usize = 4;
    /// The candidate pick.
    pub const PICK: usize = 5;
}

/// What a row records (C's LL_KIND_OUT, LL_KIND_REMAINDER).
pub mod row_kind {
    /// A generator's result against the stock.
    pub const OUT: u8 = 0;
    /// A rest loop's division.
    pub const REMAINDER: u8 = 1;
}

/// World identity's key kinds (core: world_identity.h); the row's `class` names them.
pub mod world_key {
    /// A saved ID.
    pub const SAVED: u32 = 0;
    /// A created ID.
    pub const CREATED: u32 = 1;
    /// No portable key.
    pub const NONE: u32 = 2;
}

/// X4's function behind each call site, in call order (the kept C table ll_calls holds the same targets).
pub const TARGETS: [&Function; CALLS] = [
    &ware_list::proposed::function::SORT_UNIQUE,
    &defensible::proposed::function::GENERATE_AMMO_LOADOUT,
    &defensible::proposed::function::GENERATE_DEPLOYABLE_LOADOUT,
    &defensible::proposed::function::GENERATE_UNIT_LOADOUT,
    &defensible::proposed::function::WALK_EXISTING_USERS,
    &defensible::function::PICK_EQUIPMENT_CANDIDATE,
];

/// The eight register and stack arguments of a call X4 makes through a stub, passed on unchanged.
pub type Args = [x4::Address; 8];

/// An MSVC std::string as X4 keeps a macro's ID: the inline bytes or the heap pointer, the size, the capacity.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct StdString {
    /// The text while it fits inline (capacity below 16), else its pointer in the first eight bytes.
    pub head: [u8; 16],
    /// Bytes of the text.
    pub size: u64,
    /// Bytes it can hold.
    pub capacity: u64,
}

x4::plain_struct!(StdString { head, size, capacity });

const _: () = assert!(offset_of!(StdString, size) == std_string::SIZE);
const _: () = assert!(offset_of!(StdString, capacity) == std_string::CAPACITY);

/// One row of the window (C's ll_row_t): written by the evaluating thread, published by `ready` = its index.
#[repr(C)]
pub struct RowCells {
    /// The row's index when complete, -1 while being written.
    pub ready: AtomicI64,
    /// The gate tick it was written in.
    pub tick: Cell<u64>,
    /// The container's portable key (0 none).
    pub key: Cell<u64>,
    /// The first macros' addresses.
    pub ptr: Cell<[u64; SHOWN]>,
    /// Their amounts (target or allowance).
    pub amount: Cell<[i32; SHOWN]>,
    /// Their stock (generator rows).
    pub stock: Cell<[i32; SHOWN]>,
    /// Nodes of the map.
    pub count: Cell<u32>,
    /// The rest loop's units to give out.
    pub todo: Cell<u32>,
    /// The rest loop's remainder.
    pub rem: Cell<u32>,
    /// The first macros' IDs, cut to ROW_NAME - 1 bytes, zero-filled.
    pub name: Cell<[[u8; ROW_NAME]; SHOWN]>,
    /// The call (0..CALLS) or CALLS + the rest loop.
    pub site: Cell<u8>,
    /// The key's kind (world_key).
    pub klass: Cell<u8>,
    /// row_kind.
    pub kind: Cell<u8>,
    /// 1 when the canonical order gives the rest to other macros.
    pub moved: Cell<u8>,
}

x4::cell_struct!(RowCells {
    ready,
    tick,
    key,
    ptr,
    amount,
    stock,
    count,
    todo,
    rem,
    name,
    site,
    klass,
    kind,
    moved
});

const _: () = assert!(size_of::<RowCells>() == 264);
