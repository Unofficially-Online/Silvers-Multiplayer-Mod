//! The census's state. `scopes_count::note` writes it on the simulation thread without a lock; the UI thread arms
//! and reads the status and rows, so a torn count in a row is possible.
use x4::{Cell, Flag, OwnTable};

/// Rows of the pair table (a power of two).
pub const ROWS: usize = 8192;
/// Longest script name kept in a row, with its 0.
pub const NAME_BYTES: usize = 48;

x4::c_enum! {
    /// What caused a script scope and where both sit.
    pub Kind: u32 {
        /// A script's handler run at once inside another script's, both in one sector.
        AI_SAME = 0,
        /// The same in two sectors: a write across a border inside a step.
        AI_OTHER = 1,
        /// The same, one of them in no sector.
        AI_NONE = 2,
        /// MD inside a script's run.
        MD_AI = 3,
        /// A script inside MD's.
        AI_MD = 4,
        /// MD inside MD's.
        MD_MD = 5,
        /// An event X4 delivers, its first object in the handler's sector.
        EV_SAME = 6,
        /// The same in another sector: a message across a border.
        EV_OTHER = 7,
        /// The same with no object or no sector.
        EV_NONE = 8,
        /// An MD cue's event.
        EV_MD = 9,
        /// A script's own timed run.
        RUN = 10,
    }
}

/// Kinds there are.
pub const KINDS: usize = 11;

/// The kinds' names in rows, by number.
pub const NAMES: [&str; KINDS] = [
    "ai_same", "ai_other", "ai_none", "md_ai", "ai_md", "md_md", "ev_same", "ev_other", "ev_none", "ev_md",
    "run",
];

/// One pair of the table: kind, event keyword and both scripts' names.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Pair {
    /// The pair's key (0: free row).
    pub key: u64,
    /// Scopes of this pair.
    pub count: u64,
    /// The step it was first seen in.
    pub first: u64,
    /// The event keyword (0 for a script run).
    pub keyword: u32,
    /// Its kind.
    pub kind: u8,
    /// The causing script's name, blanks as underscores.
    pub from: [u8; NAME_BYTES],
    /// The entered script's name.
    pub to: [u8; NAME_BYTES],
    /// Explicit tail padding (the C struct's).
    pub pad: [u8; 3],
}

x4::plain_struct!(Pair { key, count, first, keyword, kind, from, to, pad });

/// What the census keeps.
#[repr(C, align(16))]
pub struct State {
    /// The pair table, open addressed by key (C's `bord_table`: NULL until armed).
    pub table: Cell<Option<OwnTable<Pair, ROWS>>>,
    /// Scopes per kind.
    pub counts: Cell<[u64; KINDS]>,
    /// Pairs that found no free row within the probe length.
    pub full: Cell<u64>,
    /// The step it was armed at.
    pub first: Cell<u64>,
    /// Rows in use.
    pub used: Cell<u32>,
    /// The census is on.
    pub on: Flag,
}

/// The module's state.
pub static STATE: State = State {
    table: Cell::new(None),
    counts: Cell::new([0; KINDS]),
    full: Cell::new(0),
    first: Cell::new(0),
    used: Cell::new(0),
    on: Flag::new(false),
};
