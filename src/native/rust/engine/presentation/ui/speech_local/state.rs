//! What speech local keeps. The UI thread writes it (arm, frame, the line hooks X4 calls there); mission_owners'
//! frames call the owner enter/leave on the simulation's thread (which is the UI thread in X4's frame); the
//! counters X4's other threads may bump are atomics, as C's InterlockedIncrement64.
use core::ffi::c_int;
use core::sync::atomic::AtomicI64;

use x4::c::Opaque;
use x4::{Address, CText, Cell};

use super::c_api::{OptionFn, SpeakerFn};
use super::types::{DURS, Duration, LUA_ROWS_BYTES, ROWS, RowEntry, SPEAKERS, STARTED, Speaker, Started};

/// X4's SpeakNextLine(speak data) (C: spl_next_fn).
pub type NextFn = extern "C" fn(Opaque);
/// X4's request to speak (data, lines, priority, interrupt, recipient, source, flags, text) (C: spl_queue_fn).
pub type QueueFn = extern "C" fn(Opaque, Opaque, c_int, u8, Opaque, Opaque, u32, Opaque) -> u8;
/// X4's cut (speak data, priority) (C: spl_cut_fn).
pub type CutFn = extern "C" fn(Opaque, c_int) -> u8;
/// X4's OnSpeakFinished(speak data, interrupted) (C: spl_finish_fn).
pub type FinishFn = extern "C" fn(Opaque, u8);

/// The step's answer and the site's, the owned MD frames, the status counters.
#[repr(C, align(16))]
pub struct Answer {
    /// Armed for this session (UI thread).
    pub armed: Cell<c_int>,
    /// The answer: 1 mute, 0 play.
    pub muted: Cell<c_int>,
    /// What the speak timer's mute site holds now.
    pub site_muted: Cell<c_int>,
    /// The site takes the answer only where a line starts (the four calls are hooked).
    pub lazy: Cell<c_int>,
    /// Frames decided.
    pub frames: Cell<u64>,
    /// Site changes.
    pub toggles: Cell<u64>,
    /// Steps muted for a join's catch-up.
    pub catchup: Cell<u64>,
    /// Steps muted: this client's player away from player 1's sector.
    pub far: Cell<u64>,
    /// Steps played: in player 1's sector.
    pub near: Cell<u64>,
    /// Steps not decided (no seat, no ship, no sector).
    pub unknown: Cell<u64>,
    /// Answer changes.
    pub flips: Cell<u64>,
    /// Owned MD frames on the stack now.
    pub owner_depth: Cell<u32>,
    /// The step's answer the outermost owned frame found.
    pub owner_before: Cell<c_int>,
    /// Owned frames entered.
    pub owner_frames: Cell<u64>,
    /// Owned frames played here.
    pub owner_played: Cell<u64>,
    /// Owned frames muted here.
    pub owner_muted: Cell<u64>,
    /// The last stage ("idle", "refused", "site", "armed", "cas", "restored").
    pub stage: Cell<CText>,
}

/// The speakers, the request X4 runs now, the line hooks' state and counters.
#[repr(C, align(16))]
pub struct Lines {
    /// Tests: X4's option getter.
    pub option_original: Cell<Option<OptionFn>>,
    /// Tests: X4's speaker getter.
    pub speaker_original: Cell<Option<SpeakerFn>>,
    /// Tests: X4's SpeakNextLine.
    pub next_original: Cell<Option<NextFn>>,
    /// Tests: the player the readout runs for.
    pub player: Cell<Option<extern "C" fn() -> Opaque>>,
    /// The speakers noted with their owners.
    pub speakers: [Speaker; SPEAKERS],
    /// The request to speak X4 runs now (spl_queue, UI thread).
    pub request_data: Cell<Opaque>,
    /// Its owner slot.
    pub request_owner: Cell<u32>,
    /// The entry the next note takes when the table is full.
    pub speaker_next: Cell<u32>,
    /// The four calls and the option check are hooked.
    pub installed: Cell<c_int>,
    /// The install was tried (once per arming).
    pub tried: Cell<c_int>,
    /// The request's hook's jump (kept C writes it).
    pub queue_patched: Cell<[u8; 5]>,
    /// The request's hook is in.
    pub queue_installed: Cell<c_int>,
    /// Tests: in place of the request's trampoline.
    pub queue_original: Cell<Option<QueueFn>>,
    /// The option check's call (kept C writes it).
    pub option_patched: Cell<[u8; 5]>,
    /// The four calls' bytes (kept C writes them).
    pub next_patched: Cell<[[u8; 5]; 4]>,
    /// Lines whose speaker was noted at the readout.
    pub lines_noted: AtomicI64,
    /// Owned lines played here.
    pub lines_played: AtomicI64,
    /// Owned lines muted here.
    pub lines_muted: AtomicI64,
    /// Speakers noted in a player's cue.
    pub cues_noted: AtomicI64,
    /// Cue notes cleared by a request outside any player's cue.
    pub cues_cleared: AtomicI64,
    /// Conversation partners noted.
    pub convs_noted: AtomicI64,
    /// The session forces the target name option off by default.
    pub readout_off: Cell<c_int>,
    /// Target name checks during suppression, including those already off.
    pub readout_asked: AtomicI64,
    /// Checks for which the original answer was on.
    pub readout_off_count: AtomicI64,
    /// Requests routed to a single player without changing the owner.
    pub voices_noted: AtomicI64,
    /// The player whose input X4's input feedback answers now (input_feedback writes it around its worker).
    pub input_owner: Cell<u32>,
}

/// The subtitle picker and the lines started here.
#[repr(C, align(16))]
pub struct Subtitles {
    /// The picker's jump (kept C writes it).
    pub pick_patched: Cell<[u8; 5]>,
    /// The picker is ours.
    pub pick_installed: Cell<c_int>,
    /// Lines left out because they started muted here.
    pub pick_hidden: AtomicI64,
    /// A speak data's last start here.
    pub started: [Started; STARTED],
}

/// The cut, the first walk, the line ends and the duration scan.
#[repr(C, align(16))]
pub struct Cuts {
    /// Tests: X4's cut.
    pub cut_original: Cell<Option<CutFn>>,
    /// Tests: the set's first node (0: X4's).
    pub cut_begin: Cell<Address>,
    /// Tests: the set's header (0: X4's).
    pub cut_end: Cell<Address>,
    /// The cut call's bytes (kept C writes them).
    pub cut_patched: Cell<[u8; 5]>,
    /// The cut is ours.
    pub cut_installed: Cell<c_int>,
    /// Cuts decided per player.
    pub cut_calls: AtomicI64,
    /// Cuts that ended the player's line.
    pub cut_ended: AtomicI64,
    /// Cuts with no line of the player.
    pub cut_none: AtomicI64,
    /// Cuts left to X4 (not ours to decide).
    pub cut_plain: AtomicI64,
    /// The first walk's jump (kept C writes it).
    pub first_patched: Cell<[u8; 5]>,
    /// The first walk's stub is in.
    pub first_installed: Cell<c_int>,
    /// Lines of the requesting player: X4's compare.
    pub first_same: AtomicI64,
    /// Lines of another player: no refusal.
    pub first_other: AtomicI64,
    /// Walks not ours to decide.
    pub first_plain: AtomicI64,
    /// The line end's jump (kept C writes it).
    pub finish_patched: Cell<[u8; 5]>,
    /// The line end's entry is ours.
    pub finish_installed: Cell<c_int>,
    /// Tests: in place of the line end's trampoline.
    pub finish_original: Cell<Option<FinishFn>>,
    /// Line ends seen.
    pub finish_calls: AtomicI64,
    /// Durations that changed after their line's start.
    pub duration_changes: AtomicI64,
    /// What the frame's scan saw.
    pub durations: [Duration; DURS],
}

/// The SPEECH_* rows and the Lua rows buffer.
#[repr(C, align(16))]
pub struct Rows {
    /// The ring.
    pub ring: [RowEntry; ROWS],
    /// Rows written.
    pub written: Cell<u32>,
    /// Rows handed out.
    pub read: Cell<u32>,
    /// gate.speech_local_rows()' text (C's function-level static buffer).
    pub lua_text: Cell<[u8; LUA_ROWS_BYTES]>,
}

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The answer.
    pub answer: Answer,
    /// Speakers and line hooks.
    pub lines: Lines,
    /// Subtitles.
    pub subtitles: Subtitles,
    /// Cut, first walk, ends.
    pub cuts: Cuts,
    /// Rows.
    pub rows: Rows,
}

/// The one state.
pub static STATE: State = State {
    answer: Answer {
        armed: Cell::new(0),
        muted: Cell::new(0),
        site_muted: Cell::new(0),
        lazy: Cell::new(0),
        frames: Cell::new(0),
        toggles: Cell::new(0),
        catchup: Cell::new(0),
        far: Cell::new(0),
        near: Cell::new(0),
        unknown: Cell::new(0),
        flips: Cell::new(0),
        owner_depth: Cell::new(0),
        owner_before: Cell::new(0),
        owner_frames: Cell::new(0),
        owner_played: Cell::new(0),
        owner_muted: Cell::new(0),
        stage: Cell::new(CText::of(c"idle")),
    },
    lines: Lines {
        option_original: Cell::new(None),
        speaker_original: Cell::new(None),
        next_original: Cell::new(None),
        player: Cell::new(None),
        speakers: [const { Speaker::new() }; SPEAKERS],
        request_data: Cell::new(Opaque::NULL),
        request_owner: Cell::new(0),
        speaker_next: Cell::new(0),
        installed: Cell::new(0),
        tried: Cell::new(0),
        queue_patched: Cell::new([0; 5]),
        queue_installed: Cell::new(0),
        queue_original: Cell::new(None),
        option_patched: Cell::new([0; 5]),
        next_patched: Cell::new([[0; 5]; 4]),
        lines_noted: AtomicI64::new(0),
        lines_played: AtomicI64::new(0),
        lines_muted: AtomicI64::new(0),
        cues_noted: AtomicI64::new(0),
        cues_cleared: AtomicI64::new(0),
        convs_noted: AtomicI64::new(0),
        readout_off: Cell::new(1),
        readout_asked: AtomicI64::new(0),
        readout_off_count: AtomicI64::new(0),
        voices_noted: AtomicI64::new(0),
        input_owner: Cell::new(0),
    },
    subtitles: Subtitles {
        pick_patched: Cell::new([0; 5]),
        pick_installed: Cell::new(0),
        pick_hidden: AtomicI64::new(0),
        started: [const { Started::new() }; STARTED],
    },
    cuts: Cuts {
        cut_original: Cell::new(None),
        cut_begin: Cell::new(Address::new(0)),
        cut_end: Cell::new(Address::new(0)),
        cut_patched: Cell::new([0; 5]),
        cut_installed: Cell::new(0),
        cut_calls: AtomicI64::new(0),
        cut_ended: AtomicI64::new(0),
        cut_none: AtomicI64::new(0),
        cut_plain: AtomicI64::new(0),
        first_patched: Cell::new([0; 5]),
        first_installed: Cell::new(0),
        first_same: AtomicI64::new(0),
        first_other: AtomicI64::new(0),
        first_plain: AtomicI64::new(0),
        finish_patched: Cell::new([0; 5]),
        finish_installed: Cell::new(0),
        finish_original: Cell::new(None),
        finish_calls: AtomicI64::new(0),
        duration_changes: AtomicI64::new(0),
        durations: [const { Duration::new() }; DURS],
    },
    rows: Rows {
        ring: [const { RowEntry::new() }; ROWS],
        written: Cell::new(0),
        read: Cell::new(0),
        lua_text: Cell::new([0; LUA_ROWS_BYTES]),
    },
};
