//! The tables' entries and sizes: the speakers noted with their owners, the lines started here, the SPEECH_* rows
//! and the durations the frame's scan saw (each a C struct the tests clear whole).
use x4::{Address, Cell};

/// Speakers noted with their owners (C: SPL_SPEAKERS).
pub const SPEAKERS: usize = 24;
/// A speaker noted at the target readout's option check (C: SPL_KIND_READOUT).
pub const KIND_READOUT: u32 = 0;
/// A speaker noted at a request made in a player's own cue (C: SPL_KIND_CUE).
pub const KIND_CUE: u32 = 1;
/// An otherwise unowned line audible on a single client.
pub const KIND_VOICE: u32 = 3;
/// The person a player's conversation talks to, noted at its start's apply (C: SPL_KIND_CONV).
pub const KIND_CONV: u32 = 2;
/// Speak datas whose last start here is remembered (C: SPL_STARTED).
pub const STARTED: usize = 256;
/// The ring of SPEECH_* rows (C: SPL_ROWS).
pub const ROWS: usize = 64;
/// X4 callers kept with a SPEECH_END row (C: SPL_CHAIN).
pub const CHAIN: usize = 6;
/// The frame's remembered durations (C: SPL_DURS).
pub const DURS: usize = 64;
/// Bytes of a row's cue name with its NUL.
pub const CUE_BYTES: usize = 56;
/// Room one row of the text needs before it is begun.
pub const ROW_ROOM: usize = 420;
/// Room one input feedback row needs (lua_speech_local_rows' buffer).
pub const FEEDBACK_ROW_ROOM: usize = 200;
/// Input feedback's rows (input_feedback's IFB_ROWS).
pub const FEEDBACK_ROWS: usize = 64;
/// gate.speech_local_rows()' buffer: every row of both rings and a little more.
pub const LUA_ROWS_BYTES: usize = ROWS * ROW_ROOM + FEEDBACK_ROWS * FEEDBACK_ROW_ROOM + 16;
/// The steps of the set walks before they give up (a damaged tree).
pub const WALK_STEPS: u32 = 4096;
/// The climbs of one in-order step before it gives up.
pub const CLIMB_STEPS: u32 = 64;
/// The ancestors the sector search looks at.
pub const SECTOR_DEPTH: u32 = 24;

/// A row's kind: SPEECH_REQUEST.
pub const ROW_REQUEST: u32 = 0;
/// A row's kind: SPEECH_START.
pub const ROW_START: u32 = 1;
/// A row's kind: SPEECH_CUT.
pub const ROW_CUT: u32 = 2;
/// A row's kind: SPEECH_END.
pub const ROW_END: u32 = 3;
/// A row's kind: SPEECH_DUR.
pub const ROW_DURATION: u32 = 4;

/// A speaker noted with its owner (C's spl_speaker_entry).
#[repr(C)]
pub struct Speaker {
    /// The speaking entity's runtime ID; 0 for a free entry.
    pub id: Cell<u64>,
    /// The slot whose lines they are.
    pub owner: Cell<u32>,
    /// How it was noted (KIND_*).
    pub kind: Cell<u32>,
    /// Presentation-only slot, kept separate from the simulation owner.
    pub voice: Cell<u32>,
}
x4::cell_struct!(Speaker { id, owner, kind, voice });

impl Speaker {
    /// A free entry.
    pub const fn new() -> Self {
        Self { id: Cell::new(0), owner: Cell::new(0), kind: Cell::new(0), voice: Cell::new(0) }
    }
}

/// A speak data's last start here (C's spl_started_entry).
#[repr(C)]
pub struct Started {
    /// The speak data (as an address, compared only).
    pub data: Cell<Address>,
    /// Started muted by this client.
    pub muted: Cell<i32>,
}
x4::cell_struct!(Started { data, muted });

impl Started {
    /// An empty entry.
    pub const fn new() -> Self {
        Self { data: Cell::new(Address::new(0)), muted: Cell::new(0) }
    }
}

/// One SPEECH_* row (C's spl_row_entry); the fields' meaning depends on the kind (rows_write.rs).
#[repr(C)]
pub struct RowEntry {
    /// The gate tick.
    pub tick: Cell<u64>,
    /// The speaker's runtime ID.
    pub speaker: Cell<u64>,
    /// The cut's first line's speaker; the end's caller; the duration's old bits.
    pub first: Cell<u64>,
    /// The cut's chosen speaker; the end's clock; the duration's new bits.
    pub chosen: Cell<u64>,
    /// The line's start bits.
    pub start: Cell<u64>,
    /// The line's duration bits; the duration row's clock.
    pub duration: Cell<u64>,
    /// The line's offset.
    pub offset: Cell<u64>,
    /// The first line record's two words; the end's line index in [0].
    pub line: Cell<[u32; 2]>,
    /// The end's X4 callers (9.00 RVAs).
    pub chain: Cell<[u32; CHAIN]>,
    /// The row's kind (ROW_*).
    pub kind: Cell<u32>,
    /// The lines of the request or speak data.
    pub count: Cell<u32>,
    /// The owner slot.
    pub owner: Cell<u32>,
    /// The open scope's slot.
    pub scope: Cell<u32>,
    /// 0 played, 1 muted, 2 not decided.
    pub muted: Cell<u32>,
    /// The cut's candidates; the start's and duration's voice handle.
    pub all: Cell<u32>,
    /// The cut's candidates of the same player.
    pub same: Cell<u32>,
    /// The line's variant.
    pub variant: Cell<u32>,
    /// The speak data's state before and after X4's call.
    pub state: Cell<[i32; 2]>,
    /// The request's answer; the end's interrupted flag; the duration's thread flag.
    pub result: Cell<i32>,
    /// The cue the request was made in (NUL-terminated).
    pub cue: Cell<[u8; CUE_BYTES]>,
}
x4::cell_struct!(RowEntry {
    tick,
    speaker,
    first,
    chosen,
    start,
    duration,
    offset,
    line,
    chain,
    kind,
    count,
    owner,
    scope,
    muted,
    all,
    same,
    variant,
    state,
    result,
    cue
});

impl RowEntry {
    /// An empty row.
    pub const fn new() -> Self {
        Self {
            tick: Cell::new(0),
            speaker: Cell::new(0),
            first: Cell::new(0),
            chosen: Cell::new(0),
            start: Cell::new(0),
            duration: Cell::new(0),
            offset: Cell::new(0),
            line: Cell::new([0; 2]),
            chain: Cell::new([0; CHAIN]),
            kind: Cell::new(0),
            count: Cell::new(0),
            owner: Cell::new(0),
            scope: Cell::new(0),
            muted: Cell::new(0),
            all: Cell::new(0),
            same: Cell::new(0),
            variant: Cell::new(0),
            state: Cell::new([0; 2]),
            result: Cell::new(0),
            cue: Cell::new([0; CUE_BYTES]),
        }
    }

    /// C's memset of the row to zero.
    pub fn clear(&self) {
        self.tick.set(0);
        self.speaker.set(0);
        self.first.set(0);
        self.chosen.set(0);
        self.start.set(0);
        self.duration.set(0);
        self.offset.set(0);
        self.line.set([0; 2]);
        self.chain.set([0; CHAIN]);
        self.kind.set(0);
        self.count.set(0);
        self.owner.set(0);
        self.scope.set(0);
        self.muted.set(0);
        self.all.set(0);
        self.same.set(0);
        self.variant.set(0);
        self.state.set([0; 2]);
        self.result.set(0);
        self.cue.set([0; CUE_BYTES]);
    }
}

/// A speak data's start and duration the frame's scan saw (C's spl_dur_entry).
#[repr(C)]
pub struct Duration {
    /// The speak data (compared only).
    pub data: Cell<Address>,
    /// Its start bits then.
    pub start: Cell<u64>,
    /// Its duration bits then.
    pub duration: Cell<u64>,
}
x4::cell_struct!(Duration { data, start, duration });

impl Duration {
    /// An empty entry.
    pub const fn new() -> Self {
        Self { data: Cell::new(Address::new(0)), start: Cell::new(0), duration: Cell::new(0) }
    }
}
