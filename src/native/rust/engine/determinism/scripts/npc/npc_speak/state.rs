//! What the speech observers keep. Every observer and the Lua drains run on the UI thread (rows, speakers,
//! counts); the seen / foreign / unowned counters and the speech-time counters are interlocked (any thread); the
//! installs and restores run on the UI thread at boot and the main thread at the stop. C-named fields are
//! test-visible.
use x4::{AtomicI32, AtomicI64, Cell};

use super::types::{
    DEADLINE_LIMIT, DeadlineSample, ENQUEUE_LIMIT, ENQUEUE_LINES, EnqueueSample, FINISH_LIMIT, FinishSample,
    READY_LIMIT, ReadySample, SPEAK_LIMIT, SPEAKERS, SPEECH_TIME_RING, SpeakSample, Speaker, SpeechTimeRow,
};

/// The speaker table and each observer's rows (C's npc_speak.h .. npc_deadline.h statics).
#[repr(C, align(16))]
pub struct State {
    /// The speakers traced (C's npc_speakers).
    pub speakers: [Speaker; SPEAKERS],
    /// The last request serial handed out (C's npc_request_serial; a lifetime guard only, never a seed).
    pub request_serial: Cell<u64>,
    /// SpeakNextLine's observer.
    pub speak: Speak,
    /// The speech request entry's observer.
    pub enqueue: Enqueue,
    /// OnSpeakFinished's observer.
    pub finish: Finish,
    /// The audio length store's observer (its stub and patch are the kept C part).
    pub ready: Ready,
    /// The audio-finished route (its stub and patch are the kept C part).
    pub deadline: Deadline,
}

/// SpeakNextLine's rows, counters and patch (C's npc_speak_*).
#[repr(C)]
pub struct Speak {
    /// The rows since the last drain.
    pub samples: Cell<[SpeakSample; SPEAK_LIMIT]>,
    /// Rows in `samples`.
    pub count: Cell<u32>,
    /// Rows ever written.
    pub calls: Cell<u64>,
    /// The entry's 8 bytes as X4 has them.
    pub original_word: Cell<u64>,
    /// The entry's 8 bytes with our jump.
    pub patched_word: Cell<u64>,
    /// Calls seen in a running session (interlocked).
    pub seen: AtomicI64,
    /// Calls off the UI thread (interlocked).
    pub foreign_thread: AtomicI64,
    /// Calls for a speaker without our request (interlocked).
    pub unowned: AtomicI64,
    /// 1 while the entry jumps to our thunk.
    pub installed: Cell<i32>,
    /// 1 when the last restore put X4's word back.
    pub restored: Cell<i32>,
}

/// The speech request entry's rows and patch (C's npc_enqueue_*).
#[repr(C)]
pub struct Enqueue {
    /// The rows since the last drain.
    pub samples: Cell<[EnqueueSample; ENQUEUE_LIMIT]>,
    /// Rows in `samples`.
    pub count: Cell<u32>,
    /// Rows ever written.
    pub calls: Cell<u64>,
    /// The entry's 8 bytes as X4 has them.
    pub original_word: Cell<u64>,
    /// The entry's 8 bytes with our jump.
    pub patched_word: Cell<u64>,
    /// 1 while the entry jumps to our thunk.
    pub installed: Cell<i32>,
    /// 1 when the last restore put X4's word back.
    pub restored: Cell<i32>,
}

/// OnSpeakFinished's rows, counters and patch (C's npc_finish_*).
#[repr(C)]
pub struct Finish {
    /// The rows since the last drain.
    pub samples: Cell<[FinishSample; FINISH_LIMIT]>,
    /// Rows in `samples`.
    pub count: Cell<u32>,
    /// Rows ever written.
    pub calls: Cell<u64>,
    /// The entry's 8 bytes as X4 has them.
    pub original_word: Cell<u64>,
    /// The entry's 8 bytes with our jump.
    pub patched_word: Cell<u64>,
    /// Calls seen in a running session (interlocked).
    pub seen: AtomicI64,
    /// Calls for a speaker without an active line of ours (interlocked).
    pub unowned: AtomicI64,
    /// Calls off the UI thread (interlocked).
    pub foreign_thread: AtomicI64,
    /// 1 while the entry jumps to our thunk.
    pub installed: Cell<i32>,
    /// 1 when the last restore put X4's word back.
    pub restored: Cell<i32>,
}

/// The audio length store's rows and counters (C's npc_ready_*; the patch state is the kept C part's).
#[repr(C)]
pub struct Ready {
    /// The rows since the last drain.
    pub samples: Cell<[ReadySample; READY_LIMIT]>,
    /// Rows in `samples`.
    pub count: Cell<u32>,
    /// Rows ever written.
    pub calls: Cell<u64>,
    /// Stores for a speaker without an active line of ours.
    pub foreign: Cell<u64>,
    /// Stores seen in a running session (interlocked).
    pub seen: AtomicI64,
    /// Stores off the UI thread (interlocked).
    pub foreign_thread: AtomicI64,
}

/// The audio-finished route's rows and counters: the experiment's and speech time's (C's npc_deadline_* and
/// speech_time_*; the patch state is the kept C part's).
#[repr(C)]
pub struct Deadline {
    /// The experiment's rows since the last drain.
    pub samples: Cell<[DeadlineSample; DEADLINE_LIMIT]>,
    /// Rows in `samples`.
    pub count: Cell<u32>,
    /// Rows ever written.
    pub calls: Cell<u64>,
    /// Routes for a speaker without an active line of ours.
    pub foreign: Cell<u64>,
    /// Routes seen in a running session (interlocked).
    pub seen: AtomicI64,
    /// Routes off the UI thread (interlocked).
    pub foreign_thread: AtomicI64,
    /// The speech-time rows (a ring of SPEECH_TIME_RING by `time_published`).
    pub time_rows: Cell<[SpeechTimeRow; SPEECH_TIME_RING]>,
    /// 1 once speech time is armed (interlocked; the kept C part's arm sets it).
    pub time_armed: AtomicI32,
    /// Rows published (interlocked).
    pub time_published: AtomicI64,
    /// Lines X4's deadline check ended (interlocked).
    pub time_routed: AtomicI64,
    /// Lines with a flag that kept X4's path (interlocked).
    pub time_flagged: AtomicI64,
    /// Routed lines without a portable key (interlocked).
    pub time_unportable: AtomicI64,
    /// Routes off the UI thread (interlocked).
    pub time_foreign_thread: AtomicI64,
    /// Unreadable or ineligible lines (interlocked).
    pub time_failures: AtomicI64,
}

/// An empty request row (C's zeroed static).
pub const EMPTY_ENQUEUE: EnqueueSample = EnqueueSample {
    tick: 0,
    ordinal: 0,
    action: 0,
    exec: 0,
    saved: 0,
    recipients: [0; 2],
    before: 0,
    after: 0,
    priority: 0,
    interrupt: 0,
    flags: 0,
    count: 0,
    result: 0,
    lines: [[0; 2]; ENQUEUE_LINES],
    pad: 0,
};

/// The one State.
pub static STATE: State = State {
    speakers: [const { Speaker::empty() }; SPEAKERS],
    request_serial: Cell::new(0),
    speak: Speak {
        samples: Cell::new([SpeakSample::ZERO; SPEAK_LIMIT]),
        count: Cell::new(0),
        calls: Cell::new(0),
        original_word: Cell::new(0),
        patched_word: Cell::new(0),
        seen: AtomicI64::new(0),
        foreign_thread: AtomicI64::new(0),
        unowned: AtomicI64::new(0),
        installed: Cell::new(0),
        restored: Cell::new(0),
    },
    enqueue: Enqueue {
        samples: Cell::new([EMPTY_ENQUEUE; ENQUEUE_LIMIT]),
        count: Cell::new(0),
        calls: Cell::new(0),
        original_word: Cell::new(0),
        patched_word: Cell::new(0),
        installed: Cell::new(0),
        restored: Cell::new(0),
    },
    finish: Finish {
        samples: Cell::new([FinishSample::ZERO; FINISH_LIMIT]),
        count: Cell::new(0),
        calls: Cell::new(0),
        original_word: Cell::new(0),
        patched_word: Cell::new(0),
        seen: AtomicI64::new(0),
        unowned: AtomicI64::new(0),
        foreign_thread: AtomicI64::new(0),
        installed: Cell::new(0),
        restored: Cell::new(0),
    },
    ready: Ready {
        samples: Cell::new([ReadySample::ZERO; READY_LIMIT]),
        count: Cell::new(0),
        calls: Cell::new(0),
        foreign: Cell::new(0),
        seen: AtomicI64::new(0),
        foreign_thread: AtomicI64::new(0),
    },
    deadline: Deadline {
        samples: Cell::new([DeadlineSample::ZERO; DEADLINE_LIMIT]),
        count: Cell::new(0),
        calls: Cell::new(0),
        foreign: Cell::new(0),
        seen: AtomicI64::new(0),
        foreign_thread: AtomicI64::new(0),
        time_rows: Cell::new([SpeechTimeRow::ZERO; SPEECH_TIME_RING]),
        time_armed: AtomicI32::new(0),
        time_published: AtomicI64::new(0),
        time_routed: AtomicI64::new(0),
        time_flagged: AtomicI64::new(0),
        time_unportable: AtomicI64::new(0),
        time_foreign_thread: AtomicI64::new(0),
        time_failures: AtomicI64::new(0),
    },
};
