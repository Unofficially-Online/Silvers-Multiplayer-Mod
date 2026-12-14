//! The speaker table's record, the speak data's state and the rows of the speech observers (C's npc_speak.h,
//! npc_enqueue.h, npc_finish.h, npc_ready.h and npc_deadline.h types; tests read them field by field).
use x4::Cell;
use x4::c::Opaque;
use x4::thunk::Slot;

/// Rows of line starts between drains (C's NPC_SPEAK_LIMIT).
pub const SPEAK_LIMIT: usize = 1024;
/// Speakers traced at once (C's NPC_SPEAKERS).
pub const SPEAKERS: usize = 128;
/// Rows of speech requests between drains (C's NPC_ENQUEUE_LIMIT).
pub const ENQUEUE_LIMIT: usize = 512;
/// Line IDs kept per request (C's NPC_ENQUEUE_LINES).
pub const ENQUEUE_LINES: usize = 64;
/// Rows of line ends between drains (C's NPC_FINISH_LIMIT).
pub const FINISH_LIMIT: usize = 1024;
/// Rows of stored audio lengths between drains (C's NPC_READY_LIMIT).
pub const READY_LIMIT: usize = 1024;
/// Rows of the deadline experiment between drains (C's NPC_DEADLINE_LIMIT).
pub const DEADLINE_LIMIT: usize = 512;
/// Speech-time rows kept (C's SPEECH_TIME_RING).
pub const SPEECH_TIME_RING: usize = 256;
/// Thunk slot of SpeakNextLine's original (C's `thunk + 1152`); its dispatch is the slot after (+32).
pub const SPEAK_SLOT: u32 = 1152;
/// SpeakNextLine's thunk slot (C's `thunk + 1152`).
pub const SPEAK_THUNK: Slot = Slot::at(SPEAK_SLOT);
/// Thunk slot of the speech request entry's original (C's `thunk + 1216`).
pub const ENQUEUE_SLOT: u32 = 1216;
/// The speech request entry's thunk slot (C's `thunk + 1216`).
pub const ENQUEUE_THUNK: Slot = Slot::at(ENQUEUE_SLOT);
/// Thunk slot of OnSpeakFinished's original (C's `thunk + 1280`).
pub const FINISH_SLOT: u32 = 1280;
/// OnSpeakFinished's thunk slot (C's `thunk + 1280`).
pub const FINISH_THUNK: Slot = Slot::at(FINISH_SLOT);
/// A pair's dispatch slot follows its trampoline by this many bytes (C's `thunk + 1184` for slot 1152).
pub const DISPATCH_STEP: u32 = 32;
/// The bytes of an entry's `jmp rel32` (opcode and displacement).
pub const JUMP_BYTES: usize = 5;
/// The `nop` SpeakNextLine's patched word carries after its jump.
pub const NOP: u8 = 0x90;
/// The bytes of a speak line's three flags (interrupted, timer, subtitle) at entity_speak_data::FLAGS.
pub const FLAG_BYTES: usize = 3;

/// X4's SpeakNextLine(self) (C's npc_speak_fn).
pub type SpeakFn = extern "C" fn(Opaque);
/// X4's speech request entry (C's npc_enqueue_fn): self, line vector, priority, interrupt, recipient, source,
/// flags, text; the answer whether it was queued.
pub type EnqueueFn = extern "C" fn(Opaque, Opaque, i32, u8, Opaque, Opaque, u32, Opaque) -> u8;
/// X4's OnSpeakFinished(self, interrupted) (C's npc_finish_fn).
pub type FinishFn = extern "C" fn(Opaque, u8);

/// A speaker we traced: the request it serves and the line it speaks (C's npc_speaker; tests write it through
/// npc_speaker_find's pointer, so every field is a cell).
#[repr(C)]
pub struct Speaker {
    /// X4's speak data (NULL: a free entry).
    pub object: Cell<Opaque>,
    /// The speaking entity's runtime ID.
    pub entity: Cell<u64>,
    /// The serial of the request last bound (a local lifetime guard, never a seed).
    pub request_serial: Cell<u64>,
    /// The enqueue row of the pending request (0: none).
    pub enqueue: Cell<u64>,
    /// The NPC action that asked for it.
    pub origin: Cell<u64>,
    /// The enqueue row of the line now spoken.
    pub active_enqueue: Cell<u64>,
    /// Its NPC action.
    pub active_origin: Cell<u64>,
    /// Its start on X4's clock (double bits).
    pub active_start: Cell<u64>,
    /// The request serial of the line now spoken.
    pub active_serial: Cell<u64>,
    /// The speak row that started it.
    pub active_start_event: Cell<u64>,
    /// The request serial of the last stored audio length.
    pub ready_serial: Cell<u64>,
    /// The start row of the last stored audio length.
    pub ready_start_event: Cell<u64>,
    /// The last stored audio length (double bits).
    pub ready_duration: Cell<u64>,
    /// The page of the line now spoken.
    pub active_page: Cell<u32>,
    /// The line of the line now spoken.
    pub active_line: Cell<u32>,
    /// 1 while the active line's page, line and start are known.
    pub active_valid: Cell<u32>,
    /// Audio lengths stored for the active line.
    pub ready_count: Cell<u32>,
}
x4::cell_struct!(Speaker {
    object,
    entity,
    request_serial,
    enqueue,
    origin,
    active_enqueue,
    active_origin,
    active_start,
    active_serial,
    active_start_event,
    ready_serial,
    ready_start_event,
    ready_duration,
    active_page,
    active_line,
    active_valid,
    ready_count
});

/// A speaker's fields copied out and back whole (C's `npc_speaker previous = *speaker; ... *speaker = previous;`).
#[derive(Clone, Copy)]
pub struct SpeakerCopy {
    /// The fields in Speaker's order.
    pub object: Opaque,
    /// See Speaker.
    pub words: [u64; 12],
    /// See Speaker.
    pub small: [u32; 4],
}

impl Speaker {
    /// A free entry (C's zeroed static).
    pub const fn empty() -> Self {
        Self {
            object: Cell::new(Opaque::NULL),
            entity: Cell::new(0),
            request_serial: Cell::new(0),
            enqueue: Cell::new(0),
            origin: Cell::new(0),
            active_enqueue: Cell::new(0),
            active_origin: Cell::new(0),
            active_start: Cell::new(0),
            active_serial: Cell::new(0),
            active_start_event: Cell::new(0),
            ready_serial: Cell::new(0),
            ready_start_event: Cell::new(0),
            ready_duration: Cell::new(0),
            active_page: Cell::new(0),
            active_line: Cell::new(0),
            active_valid: Cell::new(0),
            ready_count: Cell::new(0),
        }
    }

    /// Every field, copied out.
    pub fn copy(&self) -> SpeakerCopy {
        SpeakerCopy {
            object: self.object.get(),
            words: [
                self.entity.get(),
                self.request_serial.get(),
                self.enqueue.get(),
                self.origin.get(),
                self.active_enqueue.get(),
                self.active_origin.get(),
                self.active_start.get(),
                self.active_serial.get(),
                self.active_start_event.get(),
                self.ready_serial.get(),
                self.ready_start_event.get(),
                self.ready_duration.get(),
            ],
            small: [
                self.active_page.get(),
                self.active_line.get(),
                self.active_valid.get(),
                self.ready_count.get(),
            ],
        }
    }

    /// Every field put back from `copy`, in the record's order.
    pub fn set_copy(&self, copy: &SpeakerCopy) {
        let [
            entity,
            request_serial,
            enqueue,
            origin,
            active_enqueue,
            active_origin,
            active_start,
            active_serial,
            active_start_event,
            ready_serial,
            ready_start_event,
            ready_duration,
        ] = copy.words;
        self.object.set(copy.object);
        self.entity.set(entity);
        self.request_serial.set(request_serial);
        self.enqueue.set(enqueue);
        self.origin.set(origin);
        self.active_enqueue.set(active_enqueue);
        self.active_origin.set(active_origin);
        self.active_start.set(active_start);
        self.active_serial.set(active_serial);
        self.active_start_event.set(active_start_event);
        self.ready_serial.set(ready_serial);
        self.ready_start_event.set(ready_start_event);
        self.ready_duration.set(ready_duration);
        let [active_page, active_line, active_valid, ready_count] = copy.small;
        self.active_page.set(active_page);
        self.active_line.set(active_line);
        self.active_valid.set(active_valid);
        self.ready_count.set(ready_count);
    }
}

/// The speak data's state as SpeakNextLine leaves it (C's npc_speak_state).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct SpeakState {
    /// The speak state (entity_speak_data::STATE_*).
    pub state: u32,
    /// The voice sound's handle.
    pub handle: u32,
    /// The text page.
    pub page: u32,
    /// The text line.
    pub line: u32,
    /// The text duration (double bits).
    pub duration: u64,
    /// The line's start on X4's clock (double bits).
    pub start: u64,
}

/// One NPC_SPEAK row: a line start for a traced speaker (C's npc_speak_sample).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct SpeakSample {
    /// The gate tick.
    pub tick: u64,
    /// The row's ordinal (1-based, never reset).
    pub ordinal: u64,
    /// The NPC action row running, 0 for none.
    pub action: u64,
    /// The execution row running, 0 for none.
    pub exec: u64,
    /// The entity's saved ID.
    pub saved: u64,
    /// The entity's runtime ID.
    pub entity: u64,
    /// The caller's 9.00 RVA, 0 outside the image.
    pub caller: u64,
    /// X4's unpaused real time (double bits).
    pub clock: u64,
    /// The thread's RNG word before X4's call.
    pub before: u64,
    /// And after it.
    pub after: u64,
    /// The request's enqueue row.
    pub enqueue: u64,
    /// The request's NPC action.
    pub origin: u64,
    /// The speak data before X4's call.
    pub a: SpeakState,
    /// And after it.
    pub b: SpeakState,
}

/// One NPC_ENQUEUE row: a speech request inside a traced NPC speech action (C's npc_enqueue_sample).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct EnqueueSample {
    /// The gate tick.
    pub tick: u64,
    /// The row's ordinal (1-based, never reset).
    pub ordinal: u64,
    /// The NPC action that asked.
    pub action: u64,
    /// The execution row running, 0 for none.
    pub exec: u64,
    /// The speaker's saved ID.
    pub saved: u64,
    /// The recipient's and the source's saved IDs (0: none).
    pub recipients: [u64; 2],
    /// The thread's RNG word before X4's call.
    pub before: u64,
    /// And after it.
    pub after: u64,
    /// The request's priority.
    pub priority: i32,
    /// The interrupt argument.
    pub interrupt: u32,
    /// The flags argument.
    pub flags: u32,
    /// Lines in the request.
    pub count: u32,
    /// X4's answer (1 queued).
    pub result: u32,
    /// Each line's two IDs.
    pub lines: [[u32; 2]; ENQUEUE_LINES],
    /// C's trailing padding (zero: C's memset).
    pub pad: u32,
}

/// One NPC_FINISH row: a traced line's end (C's npc_finish_sample).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct FinishSample {
    /// The gate tick.
    pub tick: u64,
    /// The row's ordinal (1-based, never reset).
    pub ordinal: u64,
    /// The line's enqueue row.
    pub enqueue: u64,
    /// The line's NPC action.
    pub origin: u64,
    /// The entity's saved ID.
    pub saved: u64,
    /// The caller's 9.00 RVA, 0 outside the image.
    pub caller: u64,
    /// X4's unpaused real time (double bits).
    pub clock: u64,
    /// The thread's RNG word before X4's call.
    pub before: u64,
    /// And after it.
    pub after: u64,
    /// X4's interrupted argument.
    pub interrupted: u32,
    /// The sound manager's enabled byte.
    pub audio: u32,
    /// The line's three flag bytes.
    pub flags: [u32; FLAG_BYTES],
    /// C's padding before `state` (zero: C's memset).
    pub pad: u32,
    /// The speak data at the end.
    pub state: SpeakState,
}

/// One NPC_READY row: the audio's stored length of a traced line (C's npc_ready_sample).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct ReadySample {
    /// The gate tick.
    pub tick: u64,
    /// The row's ordinal (1-based, never reset).
    pub ordinal: u64,
    /// The line's enqueue row.
    pub enqueue: u64,
    /// The line's NPC action.
    pub origin: u64,
    /// The entity's saved ID.
    pub saved: u64,
    /// The speak row that started the line.
    pub start_event: u64,
    /// The line's request serial.
    pub generation: u64,
    /// The audio's length (double bits).
    pub duration: u64,
    /// The text duration it replaces (double bits).
    pub estimate: u64,
    /// The line's start (double bits).
    pub start: u64,
    /// X4's unpaused real time (double bits).
    pub clock: u64,
    /// The text page.
    pub page: u32,
    /// The text line.
    pub line: u32,
    /// Stores seen for this line.
    pub repeat: u32,
    /// C's trailing padding (zero: C's memset).
    pub pad: u32,
}

/// One NPC_DEADLINE row of the experiment (C's npc_deadline_sample).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct DeadlineSample {
    /// The gate tick.
    pub tick: u64,
    /// The row's ordinal (1-based, never reset).
    pub ordinal: u64,
    /// The line's enqueue row.
    pub enqueue: u64,
    /// The line's NPC action.
    pub origin: u64,
    /// The entity's saved ID.
    pub saved: u64,
    /// The line's start (double bits).
    pub start: u64,
    /// The line's duration (double bits).
    pub duration: u64,
    /// X4's unpaused real time (double bits).
    pub clock: u64,
    /// The text page.
    pub page: u32,
    /// The text line.
    pub line: u32,
    /// 1 when routed before start + duration.
    pub early: u32,
    /// C's trailing padding (zero: C's memset).
    pub pad: u32,
}

/// One SPEECH_TIME row: a line X4's deadline check ended (C's speech_time_row_t).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct SpeechTimeRow {
    /// The gate tick.
    pub tick: u64,
    /// The entity's portable key (0: none).
    pub key: u64,
    /// The line's duration (double bits).
    pub duration: u64,
    /// The line's start (double bits).
    pub start: u64,
    /// X4's unpaused real time (double bits).
    pub clock: u64,
    /// The text page.
    pub page: u32,
    /// The text line.
    pub line: u32,
    /// The key's kind (WORLD_KEY_*).
    pub klass: u32,
    /// 1 when routed before start + duration.
    pub early: u32,
}

/// The portable key kinds (C's WORLD_KEY_* of determinism/creation/world_identity.h).
pub mod world_key {
    /// No portable key.
    pub const NONE: u32 = 2;
}

x4::plain_struct!(SpeakState { state, handle, page, line, duration, start });

impl SpeakState {
    /// All zero (C's zeroed static).
    pub const ZERO: Self = Self { state: 0, handle: 0, page: 0, line: 0, duration: 0, start: 0 };
}

impl SpeakSample {
    /// All zero (C's zeroed static and memset).
    pub const ZERO: Self = Self {
        tick: 0,
        ordinal: 0,
        action: 0,
        exec: 0,
        saved: 0,
        entity: 0,
        caller: 0,
        clock: 0,
        before: 0,
        after: 0,
        enqueue: 0,
        origin: 0,
        a: SpeakState::ZERO,
        b: SpeakState::ZERO,
    };
}

impl FinishSample {
    /// All zero (C's zeroed static and memset).
    pub const ZERO: Self = Self {
        tick: 0,
        ordinal: 0,
        enqueue: 0,
        origin: 0,
        saved: 0,
        caller: 0,
        clock: 0,
        before: 0,
        after: 0,
        interrupted: 0,
        audio: 0,
        flags: [0; FLAG_BYTES],
        pad: 0,
        state: SpeakState::ZERO,
    };
}

impl ReadySample {
    /// All zero (C's zeroed static and memset).
    pub const ZERO: Self = Self {
        tick: 0,
        ordinal: 0,
        enqueue: 0,
        origin: 0,
        saved: 0,
        start_event: 0,
        generation: 0,
        duration: 0,
        estimate: 0,
        start: 0,
        clock: 0,
        page: 0,
        line: 0,
        repeat: 0,
        pad: 0,
    };
}

impl DeadlineSample {
    /// All zero (C's zeroed static and memset).
    pub const ZERO: Self = Self {
        tick: 0,
        ordinal: 0,
        enqueue: 0,
        origin: 0,
        saved: 0,
        start: 0,
        duration: 0,
        clock: 0,
        page: 0,
        line: 0,
        early: 0,
        pad: 0,
    };
}

impl SpeechTimeRow {
    /// All zero (C's zeroed static).
    pub const ZERO: Self =
        Self { tick: 0, key: 0, duration: 0, start: 0, clock: 0, page: 0, line: 0, klass: 0, early: 0 };
}
