//! The NPC provenance's limits, flags and records (C's npc_provenance/types.h): the guard of an ExecState's
//! owner, the frame of one bracketed interpreter run, the cue token, the link, the decoded value and the row.
use core::ffi::c_char;

use x4::Cell;

/// Rows between drains (C's NPC_PROVENANCE_LIMIT).
pub const LIMIT: usize = 4096;
/// Cue tokens (C's NPC_PROVENANCE_CUES).
pub const CUES: usize = 4096;
/// Bracketed runs nested deeper than this are not framed (C's NPC_PROVENANCE_DEPTH).
pub const DEPTH: u32 = 64;
/// Ancestors followed from a cue (C's NPC_PROVENANCE_PARENTS).
pub const PARENTS: usize = 8;
/// Bytes of a link's name.
pub const NAME_TEXT: usize = 256;
/// Links of a cue kept in a row: parent, template, root, namespace.
pub const LINKS: usize = 4;
/// Event values kept in a row.
pub const VALUES: usize = 4;

/// Boot option bit 48: native_gate_npc_diag.
pub const OPTION_NPC_DIAG: u64 = 1 << 48;
/// The scope phase of a frame opened in the running session (boot phase 3).
pub const PHASE_RUNNING: u32 = 3;
/// The scope phase of a frame opened before admission (boot phase 2, by the early predicate).
pub const PHASE_EARLY: u32 = 2;

/// enter's answer: no frame (out of scope).
pub const NOT_ENTERED: i32 = 0;
/// enter's answer: a frame was opened.
pub const ENTERED: i32 = 1;
/// enter's answer: nested too deep, counted.
pub const OVERFLOWED: i32 = 2;
/// enter's answer: a reentry under an early frame out of scope, denied.
pub const DENIED: i32 = 3;

/// A frame's caller: an address in X4's image.
pub const CALLER_IMAGE: u32 = 1;
/// A frame's caller: a verified AI dispatch.
pub const CALLER_AI_DISPATCH: u32 = 2;
/// A frame's caller: none supported.
pub const CALLER_UNSUPPORTED: u32 = 3;

/// Row flag: the cue's record could not be read.
pub const FLAG_CUE: u32 = 1;
/// Row flag: a link or an ancestor could not be read.
pub const FLAG_LINK: u32 = 2;
/// Row flag: the ancestry has a cycle or is longer than PARENTS.
pub const FLAG_ANCESTRY: u32 = 4;
/// Row flag: the owner could not be read.
pub const FLAG_OWNER: u32 = 8;
/// Row flag: a value changed between the two reads.
pub const FLAG_MOVED: u32 = 16;
/// Row flag: the execution is not the current frame's cue.
pub const FLAG_UNFRAMED: u32 = 32;

/// A row's owner: ours (our bracket names it).
pub const OWNER_OURS: u32 = 1;
/// A row's owner: X4's, not covered by our bracket.
pub const OWNER_NATIVE: u32 = 2;
/// The owner's kind: a cue.
pub const OWNER_CUE: u32 = 1;
/// The owner's kind: an AI script.
pub const OWNER_AI: u32 = 2;
/// The owner's kind: anything else.
pub const OWNER_OTHER: u32 = 3;

/// A value's kind: not resolved.
pub const VALUE_UNRESOLVED: u32 = 0;
/// A value's kind: a saved object.
pub const VALUE_SAVED: u32 = 1;
/// A value's kind: an object without a saved ID.
pub const VALUE_UNMAPPED: u32 = 2;
/// A value's kind: no source.
pub const VALUE_NO_SOURCE: u32 = 3;
/// A value's kind: a cue token.
pub const VALUE_CUE: u32 = 4;
/// A value's kind: a cue not observed.
pub const VALUE_UNRESOLVED_CUE: u32 = 5;

/// The highest owner position believed (a larger one is unreadable).
pub const PC_LIMIT: u64 = 1_048_576;

/// An ExecState's owner (C's npc_provenance_guard): read by guard_read, compared whole.
#[repr(C)]
#[derive(Clone, Copy, Default, PartialEq, Eq)]
pub struct Guard {
    /// The ExecState.
    pub exec: usize,
    /// Its context value.
    pub value: usize,
    /// The owner (a cue or an AI script context).
    pub context: usize,
    /// The owner's ID.
    pub id: u64,
    /// The context value's type tag.
    pub tag: u32,
    /// C's tail padding (zero: the guard is compared whole).
    pub pad: [u8; 4],
}

impl Guard {
    /// C's zeroed guard.
    pub const ZERO: Guard = Guard { exec: 0, value: 0, context: 0, id: 0, tag: 0, pad: [0; 4] };
}

/// One bracketed interpreter run (C's npc_provenance_frame, on its caller's stack; C reads it).
#[repr(C)]
pub struct Frame {
    /// The frame around this one.
    pub previous: Cell<*mut Frame>,
    /// X4's current ExecState when the run began.
    pub native_parent: Cell<usize>,
    /// The caller as told.
    pub caller: Cell<u64>,
    /// The caller as given.
    pub caller_raw: Cell<u64>,
    /// The run's own ExecState owner (C's `self`).
    pub own: Cell<Guard>,
    /// Frames to the outermost (1).
    pub depth: Cell<u32>,
    /// 1 when its owner and X4's current ExecState were read.
    pub readable: Cell<u32>,
    /// How the caller was told (CALLER_*).
    pub caller_source: Cell<u32>,
    /// The scope phase it was opened in (PHASE_*).
    pub scope_phase: Cell<u32>,
}
x4::cell_struct!(Frame {
    previous,
    native_parent,
    caller,
    caller_raw,
    own,
    depth,
    readable,
    caller_source,
    scope_phase
});

impl Frame {
    /// C's memset of the frame to zero.
    pub fn clear(&self) {
        self.previous.set(core::ptr::null_mut());
        self.native_parent.set(0);
        self.caller.set(0);
        self.caller_raw.set(0);
        self.own.set(Guard::ZERO);
        self.depth.set(0);
        self.readable.set(0);
        self.caller_source.set(0);
        self.scope_phase.set(0);
    }
}

/// An observed cue and its local token (C's npc_provenance_cue).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct CueToken {
    /// The cue.
    pub pointer: usize,
    /// Its ID when observed.
    pub id: u64,
    /// Its token (its place in the table, from 1).
    pub token: u64,
}

impl CueToken {
    /// An empty entry.
    pub const ZERO: CueToken = CueToken { pointer: 0, id: 0, token: 0 };
}

/// A cue named in a row (C's npc_provenance_link).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Link {
    /// Its token (0 none).
    pub token: u64,
    /// Its name ("none", "unreadable", "unsupported", a cue path or an AI script).
    pub name: [c_char; NAME_TEXT],
}

impl Link {
    /// C's zeroed link.
    pub const ZERO: Link = Link { token: 0, name: [0; NAME_TEXT] };
}

/// One event value as decoded (C's npc_provenance_value).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Value {
    /// Its type tag.
    pub tag: u32,
    /// What it resolved to (VALUE_*).
    pub kind: u32,
    /// The saved ID or the cue token.
    pub value: u64,
}

impl Value {
    /// C's zeroed value.
    pub const ZERO: Value = Value { tag: 0, kind: 0, value: 0 };
}

/// One traced cue execution (C's npc_provenance_sample).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Sample {
    /// The tick.
    pub tick: u64,
    /// The NPC trigger row's ordinal.
    pub trigger: u64,
    /// The cue's activation time.
    pub time: u64,
    /// The owner's position.
    pub owner_pc: u64,
    /// The owner's action type.
    pub owner_type: u64,
    /// The owner's action.
    pub owner_action: u64,
    /// The owner's caller as told.
    pub owner_caller: u64,
    /// The owner's caller as given.
    pub owner_caller_raw: u64,
    /// The owner's pilot's saved ID.
    pub owner_saved: u64,
    /// FLAG_* of what failed.
    pub flags: u32,
    /// The event's type.
    pub event: u32,
    /// The cue's state.
    pub state: u32,
    /// The cue's target state.
    pub pending: u32,
    /// The cue's block.
    pub block: u32,
    /// The frame's depth.
    pub depth: u32,
    /// OWNER_CUE, OWNER_AI or OWNER_OTHER.
    pub owner_kind: u32,
    /// OWNER_OURS or OWNER_NATIVE.
    pub owner_status: u32,
    /// Ancestors in `ancestry`.
    pub ancestry_count: u32,
    /// How the owner's caller was told.
    pub owner_caller_source: u32,
    /// The cue.
    pub cue: Link,
    /// Its parent, template, root and namespace.
    pub links: [Link; LINKS],
    /// Its ancestors from its parent.
    pub ancestry: [Link; PARENTS],
    /// The owner.
    pub owner: Link,
    /// The event's values.
    pub values: [Value; VALUES],
}

impl Sample {
    /// C's zeroed row.
    pub const ZERO: Sample = Sample {
        tick: 0,
        trigger: 0,
        time: 0,
        owner_pc: 0,
        owner_type: 0,
        owner_action: 0,
        owner_caller: 0,
        owner_caller_raw: 0,
        owner_saved: 0,
        flags: 0,
        event: 0,
        state: 0,
        pending: 0,
        block: 0,
        depth: 0,
        owner_kind: 0,
        owner_status: 0,
        ancestry_count: 0,
        owner_caller_source: 0,
        cue: Link::ZERO,
        links: [Link::ZERO; LINKS],
        ancestry: [Link::ZERO; PARENTS],
        owner: Link::ZERO,
        values: [Value::ZERO; VALUES],
    };
}

/// Write `text` and its NUL into `to` (C's strcpy; the bytes after the NUL stay).
pub fn text_set(to: &mut [c_char], text: &[u8]) {
    let mut places = to.iter_mut();
    for (place, &byte) in places.by_ref().zip(text) {
        *place = byte as c_char;
    }
    if let Some(end) = places.next() {
        *end = 0;
    }
}
