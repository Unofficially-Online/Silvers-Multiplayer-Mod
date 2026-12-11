//! The crash note's numbers: the chain length, the first-chance budgets, the buffer sizes and the exception
//! codes it tells apart.

/// Frames of a line's call chain at most (CRASH_NOTE_CHAIN).
pub const CHAIN: u32 = 16;

/// First-chance lines in X4's image, and outside it and the gate's module (CRASH_NOTE_FIRST).
pub const FIRST: u32 = 4;

/// First-chance lines from the gate's own module (CRASH_NOTE_GATE).
pub const GATE: u32 = 2;

/// First-chance lines after a session world's teardown (CRASH_NOTE_AFTER).
pub const AFTER: u32 = 12;

/// Wide characters of a Windows path buffer (MAX_PATH).
pub const PATH_UNITS: usize = 260;

/// Bytes of a line's buffer (C's char crash_note_line[2048] and its two twins).
pub const LINE_BYTES: usize = 2048;

/// Bytes of a place text (C's char where[96]).
pub const WHERE_BYTES: usize = 96;

/// Bytes of the exit line's label (C's char label[128]).
pub const LABEL_BYTES: usize = 128;

/// Bytes of the filter-replaced line (C's char line[200]).
pub const REPLACED_BYTES: usize = 200;

/// Room a frame of the chain needs in the line (a place text is under 96 bytes).
pub const FRAME_ROOM: usize = 100;

/// Windows' EXCEPTION_CONTINUE_SEARCH.
pub const CONTINUE_SEARCH: i32 = 0;

/// Windows' EXCEPTION_ACCESS_VIOLATION.
pub const ACCESS_VIOLATION: u32 = 0xc000_0005;

/// Windows' EXCEPTION_GUARD_PAGE (stack growth).
pub const GUARD_PAGE: u32 = 0x8000_0001;

/// A debugger's thread-name notice.
pub const THREAD_NAME: u32 = 0x406d_1388;

/// A debugger's debug-string notice (DBG_PRINTEXCEPTION_C).
pub const DEBUG_STRING: u32 = 0x4001_0006;

/// A debugger's wide debug-string notice (DBG_PRINTEXCEPTION_WIDE_C).
pub const DEBUG_STRING_WIDE: u32 = 0x4001_000a;
