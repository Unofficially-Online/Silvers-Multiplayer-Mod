//! The package's world records the shape checks read (C's session/join/join/records.h, field for field; c_api
//! `layouts` checks every size and offset against C). The net lane's session/join/join keeps its own mirror: a
//! module reaches another only through C names, so the types are written twice and checked twice.
use x4::c::c_char;

/// PATH: a batch vector's record (C's JOIN_PATH_KIND_MANAGER).
pub const PATH_KIND_MANAGER: u32 = 0;
/// PATH: a batch's record (C's JOIN_PATH_KIND_BATCH).
pub const PATH_KIND_BATCH: u32 = 1;
/// PATH: a batch member's record (C's JOIN_PATH_KIND_MEMBER).
pub const PATH_KIND_MEMBER: u32 = 2;
/// PATH: a new Agent's record (C's JOIN_PATH_KIND_PENDING).
pub const PATH_KIND_PENDING: u32 = 3;
/// PATH: a member without a portable ID (C's JOIN_PATH_LOCAL).
pub const PATH_LOCAL: u32 = 1;

/// The bytes of a FLIGHT record's linear model state (C's JOIN_FLIGHT_STATE).
pub const FLIGHT_STATE: usize = 204;
/// The SPLINE segments a FLIGHT record may name (C's JOIN_FLIGHT_SEGMENTS).
pub const FLIGHT_SEGMENTS: u32 = 64;
/// The SPLINE pairs a FLIGHT record may name (C's JOIN_FLIGHT_PAIRS).
pub const FLIGHT_PAIRS: u32 = 128;
/// The bytes of a SPLINE record's data (C's JOIN_FLIGHT_SEGMENT).
pub const FLIGHT_SEGMENT: usize = 0xa0;
/// The parameter pairs one SPLINE pair record holds (C's JOIN_FLIGHT_PAIRS_PER).
pub const FLIGHT_PAIRS_PER: u32 = 20;
/// FLIGHT: a model other than the linear one (C's JOIN_FLIGHT_OTHER).
pub const FLIGHT_OTHER: u32 = 1;
/// FLIGHT: a model whose state is not carried (C's JOIN_FLIGHT_UNCARRIED).
pub const FLIGHT_UNCARRIED: u32 = 4;

/// The input words of an AGENT record (C's JOIN_AGENT_VALUES).
pub const AGENT_VALUES: usize = 18;
/// The flag bytes of an AGENT record (C's JOIN_AGENT_FLAGS).
pub const AGENT_FLAGS: usize = 12;
/// The flag bytes an AGENT record uses; the rest are 0 (C's JOIN_AGENT_FLAG_COUNT, flight_1.h).
pub const AGENT_FLAG_COUNT: usize = 10;

/// The references of a ROUTE record (C's JOIN_ROUTE_REFS).
pub const ROUTE_REFS: usize = 5;
/// The carried bytes of a ROUTE record (C's JOIN_ROUTE_DATA).
pub const ROUTE_DATA: usize = 168;
/// The waypoints per vector a ROUTE head may count (C's JOIN_ROUTE_POINTS).
pub const ROUTE_POINTS: u32 = 256;
/// ROUTE: an Agent's head record (C's JOIN_ROUTE_HEAD).
pub const ROUTE_HEAD: u32 = 0;
/// ROUTE: a waypoint record (C's JOIN_ROUTE_POINT).
pub const ROUTE_POINT: u32 = 1;
/// ROUTE: the unmapped reference bits (C's JOIN_ROUTE_UNMAPPED).
pub const ROUTE_UNMAPPED: u32 = 0x1f;
/// ROUTE: a point with a sub-point (C's JOIN_ROUTE_SUB).
pub const ROUTE_SUB: u32 = 0x20;
/// ROUTE: a point's connection flag (C's JOIN_ROUTE_CONN).
pub const ROUTE_CONN: u32 = 0x40;
/// ROUTE: a sub-point's connection flag (C's JOIN_ROUTE_SUB_CONN).
pub const ROUTE_SUB_CONN: u32 = 0x80;
/// ROUTE: an Agent whose points are not carried (C's JOIN_ROUTE_OTHER).
pub const ROUTE_OTHER: u32 = 0x100;
/// ROUTE: an Agent with a linear model (C's JOIN_ROUTE_LINEAR).
pub const ROUTE_LINEAR: u32 = 0x200;

/// The flight parameter slots of a PARAM record (C's JOIN_PARAM_ROLES).
pub const PARAM_ROLES: usize = 3;
/// The bytes of one PARAM slot block (C's JOIN_PARAM_SLOT).
pub const PARAM_SLOT: usize = 0x180;
/// The vectors of a DOCK record (C's JOIN_DOCK_VECTORS).
pub const DOCK_VECTORS: usize = 14;

/// The carried model bytes of a STEER record (C's JOIN_STEER_MODEL).
pub const STEER_MODEL: usize = 592;
/// The carried bytes of one STEER behaviour (C's JOIN_STEER_STATE).
pub const STEER_STATE: usize = 96;
/// STEER: behaviour 0's class is not carried (C's JOIN_STEER_UNCARRIED0; behaviour 1's is the next bit).
pub const STEER_UNCARRIED0: u32 = 4;
/// STEER: the path's points are not carried (C's JOIN_STEER_POINTS).
pub const STEER_POINTS: u32 = 16;

/// The bytes of a SOLVER record's block (C's JOIN_SOLVER_BYTES).
pub const SOLVER_BYTES: usize = 0x18f60;
/// The pointer list of a SOLVER record (C's JOIN_SOLVER_POINTERS).
pub const SOLVER_POINTERS: usize = 256;
/// SOLVER: the pointer list overflowed (C's JOIN_SOLVER_OVERFLOW).
pub const SOLVER_OVERFLOW: u32 = 2;
/// The bytes of a BULLET record's bullet (C's JOIN_BULLET_BYTES).
pub const BULLET_BYTES: usize = 0x330;
/// The bytes of a BULLET record's motion (C's JOIN_BULLET_MOTION).
pub const BULLET_MOTION: usize = 0xb0;
/// The bytes of a BULLET record's macro name (C's JOIN_BULLET_MACRO).
pub const BULLET_MACRO: usize = 64;
/// BULLET: no shooter (C's JOIN_BULLET_NO_SHOOTER).
pub const BULLET_NO_SHOOTER: u32 = 1;
/// BULLET: no macro name (C's JOIN_BULLET_NO_MACRO).
pub const BULLET_NO_MACRO: u32 = 2;
/// BULLET: no motion (C's JOIN_BULLET_NO_MOTION).
pub const BULLET_NO_MOTION: u32 = 4;

/// The bytes of a GRAV record's unit (C's JOIN_GRAV_BYTES).
pub const GRAV_BYTES: usize = 0xc8;
/// The contact lists of a GRAV record (C's JOIN_GRAV_LISTS).
pub const GRAV_LISTS: usize = 4;
/// GRAV: an active unit (C's JOIN_GRAV_ACTIVE).
pub const GRAV_ACTIVE: u32 = 1;
/// GRAV: a unit whose contacts are not carried (C's JOIN_GRAV_UNCARRIED).
pub const GRAV_UNCARRIED: u32 = 2;
/// GRAVC: a contact without a portable ID (C's JOIN_GRAVC_UNMAPPED).
pub const GRAVC_UNMAPPED: u32 = 1;
/// GRAVS: a sector's record (C's JOIN_GRAVS_SECTOR).
pub const GRAVS_SECTOR: u32 = 2;
/// GRAVS: the round-robin cursor (C's JOIN_GRAVS_CURSOR).
pub const GRAVS_CURSOR: u32 = 3;
/// GRAVS: a source without a portable ID (C's JOIN_GRAVS_UNMAPPED).
pub const GRAVS_UNMAPPED: u32 = 1;
/// GRAVS: a sector the factor pass saw (C's JOIN_GRAVS_SEEN).
pub const GRAVS_SEEN: u32 = 2;

/// The bytes of a SPLM record's model (C's JOIN_SPLM_BYTES).
pub const SPLM_BYTES: usize = 0x4c0;
/// The entries per deque a SPLM record may count (C's JOIN_SPLM_ENTRIES).
pub const SPLM_ENTRIES: u32 = 64;
/// SPLM: the model holds requests (C's JOIN_SPLM_REQUESTS).
pub const SPLM_REQUESTS: u32 = 1;
/// SPLM: the model is not carried (C's JOIN_SPLM_UNCARRIED).
pub const SPLM_UNCARRIED: u32 = 2;
/// SPLME: the entry owns a spline (C's JOIN_SPLME_SPLINE).
pub const SPLME_SPLINE: u32 = 1;
/// GRAVN: a zone group without neighbours (C's JOIN_GRAVN_NONE).
pub const GRAVN_NONE: u32 = 4;
/// GRAVP: the record holds a pose (C's JOIN_GRAVP_PRESENT).
pub const GRAVP_PRESENT: u32 = 1;
/// GRAVQ: a source without a portable ID (C's JOIN_GRAVQ_UNMAPPED).
pub const GRAVQ_UNMAPPED: u32 = 1;

/// The bytes of a JOBE record's cursor (C's JOIN_JOBE_CURSOR).
pub const JOBE_CURSOR: usize = 112;
/// EVQT: a source without any ID (C's JOIN_EVQT_UNMAPPED).
pub const EVQT_UNMAPPED: u32 = 1;
/// EVQT: a source by its runtime ID (C's JOIN_EVQT_RUNTIME).
pub const EVQT_RUNTIME: u32 = 2;
/// EVQT: an NPC created event's second record (C's JOIN_EVQT_PAYLOAD).
pub const EVQT_PAYLOAD: u32 = 4;
/// The children a VIEWK record may count (C's JOIN_VIEWK_CHILDREN).
pub const VIEWK_CHILDREN: u32 = 65536;
/// VIEWK: a child without a portable ID (C's JOIN_VIEWK_UNMAPPED).
pub const VIEWK_UNMAPPED: u32 = 1;
/// VIEWK: the children could not be read (C's JOIN_VIEWK_UNREAD).
pub const VIEWK_UNREAD: u32 = 2;
/// The access points a HWCF highway may hold (C's JOIN_HWCF_MAX).
pub const HWCF_MAX: u16 = 256;

/// A PATH record: one entry of the pathing manager's batches.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct PathRecord {
    /// A member's owner's portable key (0 for the other kinds and for local members).
    pub portable: u64,
    /// PATH_KIND_*.
    pub kind: u32,
    /// The batch vector (0 or 1).
    pub vector: u32,
    /// A vector's batch count, else the batch's index.
    pub batch: u32,
    /// A member's place, a batch's cursor.
    pub position: u32,
    /// A vector's round-robin index, a batch's member count.
    pub value: u32,
    /// A batch's flag byte, a member's PATH_LOCAL.
    pub flags: u32,
}

/// A FLIGHT record: a navigation Agent's flight control model.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct FlightRecord {
    /// The Agent's portable key.
    pub portable: u64,
    /// The model's kind (its vtable's RVA, or 1 for none).
    pub kind: u32,
    /// FLIGHT_* bits.
    pub flags: u32,
    /// The SPLINE segments it names.
    pub segments: u32,
    /// The SPLINE pairs it names.
    pub pairs: u32,
    /// A linear model's state.
    pub state: [u8; FLIGHT_STATE],
    /// 0 (C's reserved).
    pub reserved: u32,
}

/// A SPLINE record: one Bezier segment or one block of parameter pairs.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct SplineRecord {
    /// The owner's portable key.
    pub portable: u64,
    /// 0 a segment, 1 pairs (SPLMSEG: list * 2 + those).
    pub part: u32,
    /// Its index (SPLMSEG: the entry << 16 | the index).
    pub index: u32,
    /// The bytes.
    pub data: [u8; FLIGHT_SEGMENT],
}

/// An AGENT record: the Agent inputs that the linear step and the Agent update read.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct AgentRecord {
    /// The Agent's portable key.
    pub portable: u64,
    /// The input words.
    pub value: [u32; AGENT_VALUES],
    /// The flag bytes.
    pub flag: [u8; AGENT_FLAGS],
    /// The waypoints.
    pub waypoints: u16,
    /// The pending waypoints.
    pub pending: u16,
    /// The group's members.
    pub members: u16,
    /// 1 with a formation.
    pub formation: u16,
    /// 0 (C's reserved).
    pub reserved: u32,
}

/// A ROUTE record: an Agent's head or one of its waypoints.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct RouteRecord {
    /// The Agent's portable key.
    pub portable: u64,
    /// ROUTE_HEAD or ROUTE_POINT.
    pub kind: u32,
    /// The waypoint vector (0 applied, 1 pending, 2 STEERPT).
    pub list: u16,
    /// The waypoint's index.
    pub index: u16,
    /// ROUTE_* bits; the low ones mark references without a portable ID.
    pub flags: u32,
    /// 0 (C's reserved).
    pub reserved: u32,
    /// The references as portable IDs (C's ref).
    pub refs: [u64; ROUTE_REFS],
    /// The carried bytes (a head: its two counts first).
    pub data: [u8; ROUTE_DATA],
}

/// A PARAM record: an Agent's three flight parameter slots.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct ParamRecord {
    /// The Agent's portable key.
    pub portable: u64,
    /// Bit k: slot k's ID had no portable ID.
    pub flags: u32,
    /// 0 (C's reserved).
    pub reserved: u32,
    /// The slot blocks by role.
    pub slot: [[u8; PARAM_SLOT]; PARAM_ROLES],
}

/// A DOCK record: a dock or undock movement controller.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct DockRecord {
    /// The controller's portable key.
    pub portable: u64,
    /// The controller's vtable RVA.
    pub kind: u32,
    /// 0.
    pub flags: u32,
    /// The movement's time bits.
    pub time: u64,
    /// The animation.
    pub animation: u32,
    /// The two option bytes (0 or 1).
    pub option: [u8; 2],
    /// 0 (C's reserved).
    pub reserved: u16,
    /// The vectors' x, y, z bits.
    pub xyz: [u32; DOCK_VECTORS * 3],
}

/// A STEER record: a steering flight control model and its two behaviours.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct SteerRecord {
    /// The Agent's portable key.
    pub portable: u64,
    /// The unmapped ID bits and STEER_* bits.
    pub flags: u32,
    /// The model's vtable RVA.
    pub kind: u32,
    /// The two IDs as portable IDs (C's ref).
    pub refs: [u64; 2],
    /// The behaviours' vtable RVAs (0 none).
    pub behaviour: [u32; 2],
    /// The path's points.
    pub points: u16,
    /// The avoidance cache's contacts (counted only).
    pub contacts: u16,
    /// 0 (C's reserved).
    pub reserved: u32,
    /// The model's carried bytes.
    pub model: [u8; STEER_MODEL],
    /// Each behaviour's carried bytes.
    pub state: [[u8; STEER_STATE]; 2],
}

/// A SOLVER record: an Agent's motion solver, its pointers made relative.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct SolverRecord {
    /// The Agent's portable key.
    pub portable: u64,
    /// SOLVER_* bits.
    pub flags: u32,
    /// The solver's kind.
    pub kind: u32,
    /// The pointer list's length.
    pub pointers: u32,
    /// 0 (C's reserved).
    pub reserved: u32,
    /// (offset / 8) << 1 | image, in offset order.
    pub pointer: [u32; SOLVER_POINTERS],
    /// The block.
    pub data: [u8; SOLVER_BYTES],
}

/// A BULLET record: one projectile in flight at T.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct BulletRecord {
    /// The zone's portable key (or its runtime ID with the top bit).
    pub zone: u64,
    /// The shooter's portable key.
    pub shooter: u64,
    /// Its place in the zone.
    pub position: u32,
    /// The zone's count of bullets before it.
    pub index: u32,
    /// BULLET_* bits.
    pub flags: u32,
    /// The motion controller's kind.
    pub motion_kind: u32,
    /// The macro's name (C's macro).
    pub macro_name: [c_char; BULLET_MACRO],
    /// The bullet's bytes.
    pub bullet: [u8; BULLET_BYTES],
    /// The motion's bytes.
    pub motion: [u8; BULLET_MOTION],
}

/// A GRAV record: one Gravidar unit.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct GravRecord {
    /// The owner's portable key.
    pub portable: u64,
    /// The unit's vtable RVA.
    pub kind: u32,
    /// GRAV_* bits.
    pub flags: u32,
    /// The GRAVC records of each contact list.
    pub count: [u32; GRAV_LISTS],
    /// The unit's bytes.
    pub unit: [u8; GRAV_BYTES],
}

/// A GRAVC record: one contact of a unit's list.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct GravcRecord {
    /// The unit's owner's portable key.
    pub portable: u64,
    /// The list.
    pub list: u32,
    /// Its place in the list.
    pub index: u32,
    /// The contact's portable key (a dead one's runtime ID).
    pub contact: u64,
    /// GRAVC_* bits.
    pub flags: u32,
    /// 0 (C's reserved).
    pub reserved: u32,
}

/// A GRAVS record: an active source, a sector's deadline or the cursor.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct GravsRecord {
    /// The source's or sector's portable key.
    pub portable: u64,
    /// A sector's deadline bits, the cursor's place.
    pub value: u64,
    /// GRAVS kind (pending, current, sector, cursor).
    pub kind: u32,
    /// Its place (the cursor: the list's length).
    pub index: u32,
    /// GRAVS_* bits.
    pub flags: u32,
    /// 0 (C's reserved).
    pub reserved: u32,
}

/// A SPLM record: one spline flight control model.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct SplmRecord {
    /// The Agent's portable key.
    pub portable: u64,
    /// SPLM_* bits.
    pub flags: u32,
    /// Each deque's entries.
    pub entries: [u32; 2],
    /// The request count.
    pub requests: u32,
    /// Each embedded spline's segments.
    pub segments: [u32; 2],
    /// Each embedded spline's pairs.
    pub pairs: [u32; 2],
    /// 0 (C's reserved).
    pub reserved: [u32; 2],
    /// The model's bytes.
    pub model: [u8; SPLM_BYTES],
}

/// A SPLME record: one deque entry and the spline it owns.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct SplmeRecord {
    /// The Agent's portable key.
    pub portable: u64,
    /// The deque.
    pub list: u32,
    /// Its place.
    pub index: u32,
    /// SPLME_* bits.
    pub flags: u32,
    /// The spline's segments.
    pub segments: u32,
    /// The spline's pairs.
    pub pairs: u32,
    /// 0 (C's reserved).
    pub reserved: u32,
    /// The entry's bytes (its vtable 0).
    pub entry: [u8; 0x50],
    /// The spline's bytes.
    pub spline: [u8; 0x50],
}

/// A GRAVN record: one neighbour of a Gravidar zone group.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct GravnRecord {
    /// The sector's portable key.
    pub sector: u64,
    /// The zone's portable key.
    pub zone: u64,
    /// The neighbour's portable key (0 with GRAVN_NONE).
    pub neighbour: u64,
    /// GRAVN_* bits.
    pub flags: u32,
    /// 0 (C's reserved).
    pub reserved: u32,
}

/// A GRAVP record: a published view cache pose.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct GravpRecord {
    /// The component's portable key.
    pub portable: u64,
    /// The view (0 or 1).
    pub rel: u32,
    /// GRAVP_* bits.
    pub flags: u32,
    /// The pose's bytes.
    pub pose: [u8; 0x40],
}

/// A GRAVQ record: one post of the worker's private command list.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct GravqRecord {
    /// The source's portable key.
    pub portable: u64,
    /// Its place in the list.
    pub index: u32,
    /// The event's kind.
    pub kind: u32,
    /// GRAVQ_* bits.
    pub flags: u32,
    /// The event's word.
    pub event: u32,
    /// The post's time bits.
    pub time: u64,
    /// The post's two words.
    pub q: [u64; 2],
}

/// A JOBE record: the job engine's schedule at T.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct JobeRecord {
    /// The last pass's time bits.
    pub last: u64,
    /// JOBE bits.
    pub flags: u32,
    /// The cursor's length.
    pub len: u32,
    /// The cursor's printable characters, 0 behind them.
    pub cursor: [c_char; JOBE_CURSOR],
}

/// An EVQT record: one event waiting in its source at T.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct EvqtRecord {
    /// The source's portable key (with EVQT_RUNTIME its runtime ID; with EVQT_PAYLOAD the NPC's).
    pub portable: u64,
    /// The event's class: its vtable's 9.00 RVA.
    pub cls: u32,
    /// The class's type ID (C's type).
    pub event_type: u32,
    /// Its place among the source's events.
    pub index: u32,
    /// EVQT_* bits.
    pub flags: u32,
    /// The event's time bits.
    pub time: u64,
}

/// A GRAVD record: a ship's cached parent in one view.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct GravdRecord {
    /// The ship's portable key.
    pub portable: u64,
    /// The parent's portable key (0 with a flag).
    pub parent: u64,
    /// The view (0 or 1).
    pub rel: u32,
    /// GRAVD bits (none or unmapped).
    pub flags: u32,
}

/// A VIEWK record: a component's pending view flags and its children count.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct ViewkRecord {
    /// The component's portable key.
    pub portable: u64,
    /// The view (0 or 1).
    pub rel: u32,
    /// VIEWK_* bits.
    pub flags: u32,
    /// The pending view flags.
    pub vflags: u32,
    /// Its VIEWKC records.
    pub count: u32,
}

/// A VIEWKC record: one published child.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct ViewkcRecord {
    /// The component's portable key.
    pub portable: u64,
    /// The child's portable key (0 unmapped).
    pub child: u64,
    /// The view (0 or 1).
    pub rel: u32,
    /// Its place.
    pub index: u32,
}

/// A HWCF record: one access point of a highway.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct HwcfRecord {
    /// The highway's portable key.
    pub portable: u64,
    /// The point's place.
    pub index: u16,
    /// The highway's points (0: a highway with none, one record).
    pub count: u16,
    /// The fraction's bits.
    pub frac: u32,
}

/// One carried range of a steering model or behaviour (C's join_steer_range).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct SteerRange {
    /// Its offset.
    pub at: u16,
    /// Its bytes.
    pub len: u16,
    /// 1: 16-byte groups whose x, y, z lanes are carried.
    pub vectors: u8,
}

/// A behaviour class and the ranges its constructor writes (C's join_steer_class).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct SteerClass {
    /// The class's vtable RVA.
    pub vtable: u32,
    /// The ranges used.
    pub n: u32,
    /// The ranges.
    pub r: [SteerRange; 5],
}
