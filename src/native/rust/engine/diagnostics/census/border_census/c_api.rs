//! What the C unit sees of the border census while C code still reads it (tools/dev/rust_shell.py), and the
//! mirror of the C script scope record (script_rng_frame) the census reads through a pointer.
use core::ffi::{c_char, c_int};

use x4::c::{flag, refer};
use x4::{Address, Row};

use super::lua_export as methods;
use super::state::{KINDS, Pair, ROWS};
use super::{border_arm, rows_write, scopes_count, status_write};

/// The id of a script scope (determinism/scripts/md/script_rng/types.h, script_rng_identity).
#[repr(C)]
pub struct ScriptRngIdentity {
    /// The owner's saved or created ID.
    pub owner: u64,
    /// The script's ID.
    pub script: u64,
    /// The program's ID.
    pub program: u64,
    /// Extra detail of the key.
    pub detail: u64,
    /// The random stream the scope draws from.
    pub stream: u64,
    /// The AI script's context address.
    pub local: usize,
    /// SCRIPT_RNG_AI or SCRIPT_RNG_MD (0: none).
    pub kind: u32,
    /// Which instance of the script.
    pub instance: u32,
    /// 1 when the owner is a created ID.
    pub created: u32,
    /// The script's name.
    pub name: [u8; 64],
}

/// One script scope (script_rng_frame): only the fields the census reads are used.
#[repr(C)]
pub struct ScriptRngFrame {
    /// The scope that caused this one.
    parent: *const ScriptRngFrame,
    /// The scope that owns this one (a child's owner).
    owner: *const ScriptRngFrame,
    /// The tick of the scope.
    pub tick: u64,
    /// The scope's key.
    pub key: u64,
    /// The parent's key.
    pub parent_key: u64,
    /// The saved ID.
    pub saved: u64,
    /// The seed drawn for the scope.
    pub seed: u64,
    /// The scope's ordinal in its tick.
    pub ordinal: u64,
    /// Who the scope is.
    pub id: ScriptRngIdentity,
    /// What started the scope.
    pub source: u32,
    /// The scope's state.
    pub state: u32,
    /// Nesting depth.
    pub depth: u32,
    /// 1 when seeded.
    pub seeded: u32,
    /// Why it was left unkeyed.
    pub why: u32,
    /// The executing script's address.
    pub exec: usize,
    /// The program counter range begin (trace option).
    pub pc_begin: u64,
    /// The program counter range end.
    pub pc_end: u64,
    /// The range's begin.
    pub range_begin: u64,
    /// The range's end.
    pub range_end: u64,
    /// The pilot slot whose scope this frame entered.
    pub mpp_slot: u32,
}

impl ScriptRngFrame {
    /// The scope that caused this one, when there is one.
    pub fn parent(&self) -> Option<&ScriptRngFrame> {
        refer(self.parent)
    }

    /// The scope that owns this one, when there is one.
    pub fn owner(&self) -> Option<&ScriptRngFrame> {
        refer(self.owner)
    }
}

/// An AI script's id kind (script_rng's SCRIPT_RNG_AI).
pub const SCRIPT_RNG_AI: u32 = 1;
/// The scope source of a script's own run (script_rng's SR_EXEC).
pub const SR_EXEC: u32 = 1;
/// The scope source of a script's timed range (script_rng's SR_RANGE).
pub const SR_RANGE: u32 = 2;

x4::c_api! {
    module "diagnostics/census/border_census" prefix x4bord;
    functions {
        fn bord_arm() -> c_int = flag(border_arm::arm());
        fn bord_note(f: *const ScriptRngFrame, source: u32, record: usize) = {
            if let Some(frame) = refer(f) {
                scopes_count::note(frame, source, record);
            }
        };
        fn bord_status(out: *mut c_char, capacity: usize) -> c_int = status_write::status(&mut Row::begin_c(out, capacity));
        fn bord_row_text(i: u32, out: *mut c_char, capacity: usize) -> c_int = rows_write::row(&mut Row::begin_c(out, capacity), i);
    }
    lua {
        lua_border_census = methods::border_census;
        lua_border_census_status = methods::border_census_status;
        lua_border_row = methods::border_row;
    }
    imports {
        fn accept_ui() -> c_int = "accept_ui()";
        fn script_rng_armed() -> c_int = "script_rng_armed";
        fn watch(on: c_int) = "script_rng_watch = on ? bord_note : NULL";
        fn script_rng_read(source: Address, dest: &mut u64) -> c_int = "script_rng_read(source, dest, 8)";
        fn script_rng_read_bytes(source: Address, dest: &mut [u8; 24]) -> c_int = "script_rng_read(source, dest, 24)";
        fn lockstep_mix(x: u64) -> u64 = "lockstep_mix(x)";
    }
    constants {
        BORD_ROWS = ROWS;
        BORD_KINDS = KINDS;
        SCRIPT_RNG_AI = SCRIPT_RNG_AI;
        SR_EXEC = SR_EXEC;
        SR_RANGE = SR_RANGE;
    }
    layouts {
        type script_rng_identity = ScriptRngIdentity { owner: owner, script: script, program: program, detail: detail, stream: stream, local: local, kind: kind, instance: instance, created: created, name: name };
        struct script_rng_frame = ScriptRngFrame { parent: parent, owner: owner, tick: tick, key: key, parent_key: parent_key, saved: saved, seed: seed, ordinal: ordinal, id: id, source: source, state: state, depth: depth, seeded: seeded, why: why, exec: exec, pc_begin: pc_begin, pc_end: pc_end, range_begin: range_begin, range_end: range_end, mpp_slot: mpp_slot };
        type bord_row = Pair { key: key, count: count, first: first, keyword: keyword, kind: kind, from: from, to: to };
    }
}
