//! X4's code the module uses (9.00: the patched call, the pins), the record's layout and the refresh period
//! (C's players/missions/mission_waypoint/types.h and the module's own defines).
use x4::c::Opaque;
use x4::data::{guidance_record, mission_entry, mission_manager, scripts};
use x4::facts::{Function, Site};

/// The property's call of the record reader (`call rel32` to RECORD_FN; C's AMW_SITE).
pub const SITE: &Site = &scripts::proposed::site::ACTIVE_MISSION_WAYPOINT_RECORD_CALL_CD7F85;
/// The manager's active mission's guidance record, or NULL (C's AMW_RECORD_FN).
pub const RECORD_FN: &Function = &mission_manager::proposed::pin::ACTIVE_GUIDANCE_RECORD;
/// Guidance record copy: (destination, source) (C's AMW_COPY).
pub const COPY: &Function = &guidance_record::proposed::function::COPY;
/// The route of a record from X4's player: (record) (C's AMW_ROUTE).
pub const ROUTE: &Function = &guidance_record::proposed::function::ROUTE_FROM_PLAYER;
/// Guidance record destructor: (record) (C's AMW_FREE).
pub const FREE: &Function = &guidance_record::proposed::pin::DESTROY;
/// The pins, in C's order: the site's bytes, the reader, the manager's update, copy, route, free.
pub const PINS: [&Function; 6] = [
    &scripts::proposed::pin::ACTIVE_MISSION_WAYPOINT_RECORD_CALL,
    RECORD_FN,
    &mission_manager::proposed::function::UPDATE_GUIDANCE,
    COPY,
    ROUTE,
    FREE,
];
/// A mission entry's targets, the update's source (C's AMW_ENTRY_TARGETS).
pub const ENTRY_TARGETS: usize = mission_entry::proposed::TARGETS;
/// The waypoint's ID in a guidance record (C's AMW_RECORD_WAYPOINT).
pub const RECORD_WAYPOINT: usize = guidance_record::proposed::WAYPOINT_ID;
/// Our record: X4's update keeps its copy in a smaller frame (C's AMW_RECORD_BYTES).
pub const RECORD_BYTES: usize = 0x400;
/// Ticks between two refreshes of a slot (X4's own timer: 150).
pub const PERIOD: u64 = 30;
/// The tick of the period a slot refreshes at.
pub const PHASE: u64 = 7;
/// The last player slot (players 1..8; C's PILOT_SLOTS).
pub const LAST_SLOT: u32 = 8;
/// The per-slot tables' length: index 1..LAST_SLOT (C's AMW_SLOTS).
pub const SLOTS: usize = LAST_SLOT as usize + 1;
/// The page of the jump to the record function.
pub const PAGE: usize = 0x1000;
/// `call rel32`'s opcode.
pub const CALL: u8 = 0xe8;
/// The bytes of `call rel32`.
pub const CALL_BYTES: usize = 5;
/// X4's record reader: (manager) -> record or NULL (C's amw_record_fn).
pub type RecordFn = extern "C" fn(Opaque) -> Opaque;
/// X4's record copy: (destination, source) (C's amw_copy_fn).
pub type CopyFn = extern "C" fn(Opaque, *const core::ffi::c_void);
/// X4's route and free of a record: (record) (C's amw_record_op).
pub type RecordOp = extern "C" fn(Opaque);
