//! Body pose's constants, modes, sites and records (C: determinism/physics/body_pose/types.h).
use x4::data::{destructible, navigation_agent, npc};
use x4::facts::Function;
use x4::{AtomicI64, Cell};

/// Calls redirected: CreateBody, mining and both greeting tests.
pub const SITES: usize = 4;
/// CreateBody's call (C's BPOSE_SITE_CREATE); also what an out-of-range site index becomes.
pub const SITE_CREATE: u32 = 0;
/// The greeting test's call for the player (C's BPOSE_SITE_GREET).
pub const SITE_GREET: u32 = 1;
/// The greeting test's call for another NPC of the room (C's BPOSE_SITE_NPC).
pub const SITE_NPC: u32 = 2;
/// Asteroid surface picker.
pub const SITE_MINING: u32 = 3;
/// The surface picker's transform call, pinned along with its caller in dock_contact.h.
pub const MINING_CALL: u32 = 0x006e_6e3f;
/// Rows kept in the ring.
pub const RING: usize = 4096;
/// Rows written in one tick at most.
pub const ROWS_PER_TICK: i64 = 256;
/// The gate stop asked for on a failure or a changed site (180 is path transforms').
pub const STOP_REASON: u32 = 181;
/// A greeting site's call whose answer lies within this many metres gets a row (either answer).
pub const NEAR_METRES: f32 = 10.0;
/// Bytes of the view word test after its opcode (both forms).
pub const ACTIVE_BYTES: usize = 10;
/// The view word test's opcode (`test`), the byte before the patched ones.
pub const ACTIVE_OPCODE: u8 = 0xf7;
/// X4's view word test: `[rax+rdi+0x11c], 0x10000` (the published bank's flags word).
pub const ACTIVE_ORIGINAL: [u8; ACTIVE_BYTES] = [0x84, 0x38, 0x1c, 0x01, 0, 0, 0, 0, 0x01, 0];
/// Ours: `[rdi+0xd0], 0xff00; nop` (the live in-universe byte at +0xd1).
pub const ACTIVE_PATCHED: [u8; ACTIVE_BYTES] = [0x87, 0xd0, 0, 0, 0, 0, 0xff, 0, 0, 0x90];
/// The published flags word's bit the view word test reads.
pub const VIEW_ACTIVE_BIT: u32 = 0x10000;
/// Pathing's view word tests (native_gate_body_pose_refs): the reference setter's and the target check's.
pub const REFS: usize = 2;
/// Bytes of a pathing view word test after its opcode (both forms).
pub const REFS_BYTES: usize = 10;
/// Where each pathing test's bytes after its opcode (`test`, 0xf7) lie: X4's reference setter 0xe93fd0 (it
/// refuses a new reference whose published view word lacks 'connected' and stores none), then the target
/// check 0xe8d850 (it builds a TargetInvalidEvent on the same test).
pub const REFS_AT: [u32; REFS] = [
    navigation_agent::proposed::site::SET_REFERENCE_VIEW_WORD_TEST.rva,
    navigation_agent::proposed::site::CHECK_PATH_TARGETS_VIEW_WORD_TEST.rva,
];
/// X4's pathing test: `[rcx+rax+0x11c], 0x10000` (the published bank's flags word).
pub const REFS_ORIGINAL: [u8; REFS_BYTES] = [0x84, 0x01, 0x1c, 0x01, 0, 0, 0, 0, 0x01, 0];
/// Ours: `[rax+riz+0xd0], 0xff00` (the live connected byte at +0xd1): the same eleven bytes with a SIB byte,
/// so the last keeps its 0 and every changed byte lies in one aligned 16-byte block at both sites (one
/// compare-and-swap, no torn instruction).
pub const REFS_PATCHED: [u8; REFS_BYTES] = [0x84, 0x20, 0xd0, 0, 0, 0, 0, 0xff, 0, 0];
/// Bytes of the stubs' page.
pub const PAGE_BYTES: usize = 0x1000;
/// Bytes from one stub to the next on the page.
pub const STUB_STRIDE: u32 = 0x10;
/// Bytes of the stubs together (C's `0x10 * BPOSE_SITES`).
pub const STUBS_BYTES: u32 = STUB_STRIDE * (SITES as u32 + 1);
/// Margin a site's displacement to the page keeps from the rel32 limits (C's 0x10000).
pub const REACH_MARGIN: i64 = 0x10000;
/// Floats of a transform matrix.
pub const MATRIX: usize = 16;
/// A transform matrix as X4 lays it out (position, then three axes, each four floats).
pub type Matrix = [f32; MATRIX];

/// A matrix on 16 bytes, as C's `__declspec(align(16)) float m[16]` that X4's transforms write into.
#[repr(C, align(16))]
#[derive(Clone, Copy)]
pub struct AlignedMatrix(pub Matrix);

x4::c_enum! {
    /// What the sites do (native_gate_body_pose).
    pub Mode: i32 {
        /// Not armed.
        OFF = 0,
        /// The default: the simulation's pose replaces X4's view-cache pose.
        SIM = 1,
        /// Both are computed and compared; X4's pose stays.
        OBSERVE = 2,
    }
}

/// What kind of row a ring row is (its `kind` field) and the names rows give them.
pub mod row_kind {
    /// 'sim': the poses differed, ours was used.
    pub const SIM: u32 = 0;
    /// 'observe': the poses differed, X4's was kept.
    pub const OBSERVE: u32 = 1;
    /// A call off the MoveWorker (X4's pose only).
    pub const OTHER: u32 = 2;
    /// A greeting site's call within NEAR_METRES.
    pub const NEAR: u32 = 3;
    /// The kinds' names in rows, by kind.
    pub const NAMES: [&str; 4] = ["sim", "observe", "other", "near"];
}

/// One redirected call: its fact, its name in rows and the pins that must hold before it is swapped.
pub struct SiteCall {
    /// The call instruction (its rel32 follows the opcode).
    pub rva: u32,
    /// Its name in rows and the status.
    pub name: &'static str,
    /// The pinned code around it, in C's order (one or two).
    pub pins: &'static [&'static Function],
}

/// The four calls of GetWorldTransform, in C's order (bpose_sites).
pub const SITE_CALLS: [SiteCall; SITES] = [
    SiteCall {
        rva: destructible::proposed::site::CREATE_BODY_VIEW_TRANSFORM_CALL.rva,
        name: "create",
        pins: &[&destructible::proposed::pin::CREATE_BODY_WHOLE],
    },
    SiteCall {
        rva: npc::proposed::site::GREETING_TEST_PLAYER_TRANSFORM_CALL_6C579D.rva,
        name: "greet",
        pins: &[
            &npc::proposed::pin::GREETING_TEST_HEAD,
            &npc::proposed::pin::GREETING_TEST_PLAYER_TRANSFORM_CALL,
        ],
    },
    SiteCall {
        rva: npc::proposed::site::GREETING_TEST_NPC_TRANSFORM_CALL.rva,
        name: "npc",
        pins: &[
            &npc::proposed::pin::GREETING_TEST_HEAD,
            &npc::proposed::pin::GREETING_TEST_NPC_TRANSFORM_SETUP,
        ],
    },
    SiteCall { rva: MINING_CALL, name: "mining", pins: &[] },
];

/// A portable reference (C's ptf_ref_t, path transforms' record): the key of a component or of its nearest keyed
/// ancestor, its class, the links walked (0xff: none found).
#[repr(C)]
#[derive(Clone, Copy, Default, PartialEq, Eq)]
pub struct PortableRef {
    /// The portable key, 0 none.
    pub key: u64,
    /// World identity's class of the key.
    pub klass: u32,
    /// Links walked up to the keyed one.
    pub depth: u32,
}
x4::plain_struct!(PortableRef { key, klass, depth });

/// A row of the ring (C's bpose_row_t), written field by field; `ready` is the row's index + 1 once written.
#[repr(C)]
pub struct RowCells {
    /// The row's index + 1 when complete, 0 while being written.
    pub ready: AtomicI64,
    /// The tick it was written in.
    pub tick: Cell<u64>,
    /// The row's kind (row_kind).
    pub kind: Cell<u32>,
    /// The site (index into SITE_CALLS).
    pub site: Cell<u32>,
    /// a's portable reference.
    pub a: Cell<PortableRef>,
    /// b's portable reference.
    pub b: Cell<PortableRef>,
    /// a's controller's canonical vtable RVA (0 none, 0xffffffff outside the image).
    pub ctrl_vt: Cell<u32>,
    /// The game time of the composed pose (0 for a call off the MoveWorker).
    pub time: Cell<f64>,
    /// The simulation's pose (zeros for a call off the MoveWorker).
    pub sim: Cell<Matrix>,
    /// X4's pose.
    pub native: Cell<Matrix>,
}
x4::cell_struct!(RowCells { ready, tick, kind, site, a, b, ctrl_vt, time, sim, native });

const _: () = assert!(size_of::<RowCells>() == 200);
